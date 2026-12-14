//SPDX-FileCopyrightText: 2018 - 2026 UnionTech Software Technology Co., Ltd.
//
//SPDX-License-Identifier: GPL-3.0-or-later

#include "personalizationinterface.h"
#include "operation/personalizationexport.hpp"
#include "operation/treelandworker.h"
#include "operation/x11worker.h"
#include "dccfactory.h"
#include "model/thememodel.h"
#include "model/wallpapermodel.h"
#include "utils.hpp"

#include <QIcon>
#include <QtQml>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QUuid>
#include <QColor>
#include <DGuiApplicationHelper>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QScreen>
#include <QUrl>

#define PICKER_SERVICE "com.deepin.Picker"
#define PICKER_PATH "/com/deepin/Picker"

PersonalizationInterface::PersonalizationInterface(QObject *parent) 
: QObject(parent)
, m_model(new PersonalizationModel(this))
, m_pickerId(QUuid::createUuid().toString())
, m_pickerAvailable(false)
{
    qmlRegisterType<PersonalizationExport>("org.deepin.dcc.personalization", 1, 0, "PersonalizationData");
    if (Dtk::Gui::DGuiApplicationHelper::testAttribute(Dtk::Gui::DGuiApplicationHelper::IsWaylandPlatform)) {
        m_work = new TreeLandWorker(m_model, this);
    } else {
        m_work = new X11Worker(m_model, this);
    }

    qmlRegisterUncreatableMetaObject(WallpaperEnums::staticMetaObject, "org.deepin.dcc.personalization", 1, 0, "WallpaperEnums", "WallpaperEnums namespace");
    qmlRegisterType<PersonalizationExport>("org.deepin.dcc.personalization", 1, 0, "PersonalizationExport");


    m_pickerAvailable = checkPickerService();
    if (m_pickerAvailable) {
        QDBusConnection::sessionBus().connect(PICKER_SERVICE, PICKER_PATH, PICKER_SERVICE,
                                              "colorPicked", this, SLOT(onPickerColorPicked(QString,QString)));
        qDebug() << "Picker service is available, using DBus picker";
    } else {
        qDebug() << "Picker service is not available, will use Qt's built-in color picker";
    }
}

QString PersonalizationInterface::platformName()
{
    return qApp->platformName();
}

void PersonalizationInterface::handleCmdParam(PersonalizationExport::ModuleType type, const QString &cmdParam)
{
    // parse cmd param
    QMap<QString, QString> paramMap;
    QStringList paramPairs = cmdParam.split('&');

    for (const auto &paramPair : paramPairs) {
        QStringList keyValue = paramPair.split('=');

        if (keyValue.size() == 2) {
            QString key = keyValue[0].trimmed();
            QString value = keyValue[1].trimmed();
            paramMap.insert(key, value);
        }
    }

    // handle cmd param
    if (type == PersonalizationExport::Theme) {
        QString operatorType;
        QString value;
        operatorType = paramMap.value("type");
        value = paramMap.value("value");

        if (operatorType == "themeType") {
            bool keepAuto = paramMap.value("keepAuto") == "true";
            if (value == "light") {
                m_work->setAppearanceTheme(".light", keepAuto);
            } else if (value == "dark") {
                m_work->setAppearanceTheme(".dark", keepAuto);
            } else if (value == "auto") {
                m_work->setAppearanceTheme("", keepAuto);
            }
        }
    } else if (type == PersonalizationExport::Wallpaper) {
        QString url;
        QString type;
        QString monitor;
        url = paramMap.value("url");
        if (!isURI(url) && QFile::exists(url)) {
            url = QUrl::fromLocalFile(url).toString();
        }
        type = paramMap.value("type");
        monitor = paramMap.value("monitor");
        if (monitor.isEmpty()) {
            monitor = m_model->getCurrentSelectScreen();
        }
        if (url.isEmpty()) {
            return;
        }
        if (type == "lock") {
            m_work->setLockBackForMonitor(monitor, url);
        } else if (type == "desktop") {
            m_work->setBackgroundForMonitor(monitor, url);
        } else if (type.isEmpty()) {
            m_work->setLockBackForMonitor(monitor, url);
            m_work->setBackgroundForMonitor(monitor, url);
        }
    }
}

bool PersonalizationInterface::checkPickerService()
{
    QDBusConnectionInterface *interface = QDBusConnection::sessionBus().interface();
    if (!interface) {
        return false;
    }

    if (interface->isServiceRegistered(PICKER_SERVICE)) {
        return true;
    }

    QStringList activatableServices = interface->activatableServiceNames();
    return activatableServices.contains(PICKER_SERVICE);
}

void PersonalizationInterface::startPicker()
{
    if (!m_pickerAvailable) {
        qWarning() << "Picker service is not available";
        Q_EMIT pickerError(tr("Picker service is not available"));
        return;
    }

    QDBusMessage msg = QDBusMessage::createMethodCall(PICKER_SERVICE, PICKER_PATH,
                                                      PICKER_SERVICE, "StartPick");
    msg.setArguments({QVariant::fromValue(m_pickerId)});
    QDBusConnection::sessionBus().asyncCall(msg, 5);

    qDebug() << "Picker service called with ID:" << m_pickerId;
}

void PersonalizationInterface::onPickerColorPicked(const QString &uuid, const QString &colorName)
{
    if (uuid != m_pickerId)
        return;

    qDebug() << "Picked color:" << colorName << "for session:" << uuid;

    QColor color(colorName);
    if (color.isValid()) {
        Q_EMIT colorPicked(color.name());
    } else {
        Q_EMIT pickerError(tr("Invalid color format: %1").arg(colorName));
    }
}

void PersonalizationInterface::initialized()
{
}

void PersonalizationInterface::active()
{
    if (m_dataActive) {
        return;
    }
    m_dataActive = true;
    m_work->active();
    m_work->refreshTheme();
    m_work->refreshFont();
    m_activeColorPair = m_work->activeColors().toLower();
    if (!m_activeColorPair.isEmpty()) {
        Q_EMIT dataReady();
    }

    connect(m_model, &PersonalizationModel::onActiveColorChanged, this,
            [this](const QString &color) {
        if (!m_dataActive) {
            return;
        }
        QStringList pair = m_activeColorPair.split(QLatin1Char(','));
        const QString hex = color.toLower();
        if (pair.size() < 2) {
            pair = { hex, hex };
        } else if (Dtk::Gui::DGuiApplicationHelper::instance()->themeType()
                   == Dtk::Gui::DGuiApplicationHelper::DarkType) {
            pair[1] = hex;
        } else {
            pair[0] = hex;
        }
        m_activeColorPair = pair.join(QLatin1Char(','));
        Q_EMIT propertiesChanged({ { QStringLiteral("activeColor"), m_activeColorPair } });
    });
    connect(m_model, &PersonalizationModel::wallpaperMapChanged, this,
            [this](const QVariantMap &map) {
        if (!m_dataActive) {
            return;
        }
        QVariantMap properties;
        for (auto it = map.cbegin(); it != map.cend(); ++it) {
            properties.insert(QStringLiteral("wallpaper@") + it.key(), it.value());
        }
        if (!map.isEmpty()) {
            Q_EMIT dataReady();
        }
        if (!properties.isEmpty()) {
            Q_EMIT propertiesChanged(properties);
        }
    });
    connect(m_model->getGlobalThemeModel(), &ThemeModel::defaultChanged, this, [this]() {
        if (m_dataActive) {
            Q_EMIT propertiesChanged({ { QStringLiteral("themeType"), currentThemeType() } });
        }
    });
    connect(m_model->getSysWallpaperModel(), &QAbstractItemModel::modelReset, this, [this]() {
        m_sysListLoaded = true;
        if (m_sysListLoaded && m_solidListLoaded && !m_listsReady) {
            m_listsReady = true;
            Q_EMIT dataReady();
        }
    });
    connect(m_model->getSolidWallpaperModel(), &QAbstractItemModel::modelReset, this, [this]() {
        m_solidListLoaded = true;
        if (m_sysListLoaded && m_solidListLoaded && !m_listsReady) {
            m_listsReady = true;
            Q_EMIT dataReady();
        }
    });
    connect(qApp, &QGuiApplication::screenAdded, this, [this]() {
        Q_EMIT propertiesChanged({ { QStringLiteral("monitors"), screenNames() } });
    });
    connect(qApp, &QGuiApplication::screenRemoved, this, [this]() {
        Q_EMIT propertiesChanged({ { QStringLiteral("monitors"), screenNames() } });
    });
}

void PersonalizationInterface::deactive()
{
    m_dataActive = false;
    m_work->deactive();
}

QStringList PersonalizationInterface::screenNames() const
{
    QStringList names;
    for (const QScreen *screen : QGuiApplication::screens()) {
        if (!screen->name().isEmpty() && !names.contains(screen->name())) {
            names.append(screen->name());
        }
    }
    if (names.isEmpty()) {
        names = m_model->getScreens();
    }
    return names;
}

QString PersonalizationInterface::defaultWallpaperScreen() const
{
    if (const QScreen *screen = QGuiApplication::primaryScreen()) {
        if (!screen->name().isEmpty()) {
            return screen->name();
        }
    }
    const QString current = m_model->getCurrentSelectScreen();
    if (!current.isEmpty()) {
        return current;
    }
    return screenNames().value(0);
}

QString PersonalizationInterface::currentThemeType() const
{
    const QString theme = m_model->getGlobalThemeModel()->getDefault();
    if (theme.endsWith(QStringLiteral(".light"))) {
        return QStringLiteral("light");
    }
    if (theme.endsWith(QStringLiteral(".dark"))) {
        return QStringLiteral("dark");
    }
    return QStringLiteral("auto");
}

dccV25::DataReply PersonalizationInterface::get(const QVariantMap &param, const QString &caller)
{
    Q_UNUSED(caller)

    if (param.contains(QStringLiteral("keys"))) {
        return { dccV25::DataStatus::Ok,
                 { { QStringLiteral("keys"),
                     QStringList { QStringLiteral("activeColor"), QStringLiteral("themeType"),
                                   QStringLiteral("wallpaper"), QStringLiteral("monitors"),
                                   QStringLiteral("wallpapers"), QStringLiteral("solidWallpapers") } } },
                 {} };
    }
    if (param.isEmpty()) {
        return { dccV25::DataStatus::InvalidArgs, {}, QStringLiteral("empty request") };
    }
    if (!m_dataActive) {
        return { dccV25::DataStatus::NotReady, {}, QStringLiteral("backend not started") };
    }

    const auto wallpaperUrls = [](WallpaperModel *model) {
        QStringList urls;
        for (int i = 0; i < model->rowCount(); ++i) {
            const QString url = model->data(model->index(i, 0), Item_Url_Role).toString();
            if (!url.isEmpty()) {
                urls.append(url);
            }
        }
        return urls;
    };

    QVariantMap result;
    for (auto it = param.cbegin(); it != param.cend(); ++it) {
        const QString &key = it.key();
        if (key == QStringLiteral("activeColor")) {
            if (m_activeColorPair.isEmpty()) {
                return { dccV25::DataStatus::NotReady, {}, QStringLiteral("activeColor not loaded") };
            }
            result.insert(key, m_activeColorPair);
        } else if (key == QStringLiteral("themeType")) {
            result.insert(key, currentThemeType());
        } else if (key == QStringLiteral("monitors")) {
            result.insert(key, screenNames());
        } else if (key == QStringLiteral("wallpapers")) {
            if (!m_listsReady) {
                return { dccV25::DataStatus::NotReady, {}, QStringLiteral("wallpaper list not ready") };
            }
            result.insert(key, wallpaperUrls(m_model->getSysWallpaperModel()));
        } else if (key == QStringLiteral("solidWallpapers")) {
            if (!m_listsReady) {
                return { dccV25::DataStatus::NotReady, {}, QStringLiteral("wallpaper list not ready") };
            }
            result.insert(key, wallpaperUrls(m_model->getSolidWallpaperModel()));
        } else if (key == QStringLiteral("wallpaper")
                   || key.startsWith(QStringLiteral("wallpaper@"))) {
            QString screen;
            if (key == QStringLiteral("wallpaper")) {
                screen = defaultWallpaperScreen();
            } else {
                screen = key.mid(QStringLiteral("wallpaper@").size());
                if (!screenNames().contains(screen)) {
                    return { dccV25::DataStatus::InvalidArgs, {},
                             QStringLiteral("unknown monitor: ") + screen };
                }
            }
            const QVariantMap map = m_model->getWallpaperMap();
            if (map.isEmpty()) {
                return { dccV25::DataStatus::NotReady, {}, QStringLiteral("wallpaper not loaded") };
            }
            result.insert(key, map.value(screen).toString());
        } else {
            return { dccV25::DataStatus::InvalidArgs, {}, QStringLiteral("unknown key: ") + key };
        }
    }
    return { dccV25::DataStatus::Ok, result, {} };
}

dccV25::DataReply PersonalizationInterface::set(const QVariantMap &param, const QString &caller)
{
    Q_UNUSED(caller)

    if (param.isEmpty()) {
        return { dccV25::DataStatus::InvalidArgs, {}, QStringLiteral("empty request") };
    }
    if (!m_dataActive) {
        return { dccV25::DataStatus::NotReady, {}, QStringLiteral("backend not started") };
    }

    static const QRegularExpression colorPattern(QStringLiteral("^#[0-9a-fA-F]{6}$"));
    QVariantMap result;
    for (auto it = param.cbegin(); it != param.cend(); ++it) {
        const QString &key = it.key();
        const QString value = it.value().toString();

        if (key == QStringLiteral("activeColor")) {
            // 接受 "#rrggbb" 或 "#rrggbb,#rrggbb"（浅色,深色）；单值时两个主题取同色
            const QStringList input = value.split(QLatin1Char(','));
            if (input.size() > 2
                    || !colorPattern.match(input.value(0)).hasMatch()
                    || (input.size() == 2 && !colorPattern.match(input.value(1)).hasMatch())) {
                return { dccV25::DataStatus::InvalidArgs, {},
                         QStringLiteral("invalid activeColor: ") + value };
            }
            const QString light = input.value(0).toLower();
            const QString dark = (input.size() == 2 ? input.value(1) : light).toLower();
            m_activeColorPair = light + QLatin1Char(',') + dark;
            m_work->setActiveColors(m_activeColorPair);
            const bool darkTheme = Dtk::Gui::DGuiApplicationHelper::instance()->themeType()
                    == Dtk::Gui::DGuiApplicationHelper::DarkType;
            m_model->setActiveColor(darkTheme ? dark : light);
            result.insert(key, QString());
            continue;
        }

        if (key == QStringLiteral("themeType")) {
            if (value != QStringLiteral("light") && value != QStringLiteral("dark")
                    && value != QStringLiteral("auto")) {
                return { dccV25::DataStatus::InvalidArgs, {},
                         QStringLiteral("invalid themeType: ") + value };
            }
            const QString suffix = value == QStringLiteral("light")
                    ? QStringLiteral(".light")
                    : (value == QStringLiteral("dark") ? QStringLiteral(".dark") : QString());
            m_work->setAppearanceTheme(suffix, value == QStringLiteral("auto"));
            result.insert(key, QString());
            continue;
        }

        if (key == QStringLiteral("wallpaper") || key.startsWith(QStringLiteral("wallpaper@"))) {
            QString screen;
            if (key == QStringLiteral("wallpaper")) {
                screen = defaultWallpaperScreen();
            } else {
                screen = key.mid(QStringLiteral("wallpaper@").size());
                if (!screenNames().contains(screen)) {
                    return { dccV25::DataStatus::InvalidArgs, {},
                             QStringLiteral("unknown monitor: ") + screen };
                }
            }
            if (value.isEmpty()) {
                return { dccV25::DataStatus::InvalidArgs, {},
                         QStringLiteral("empty wallpaper: ") + key };
            }
            QString path = value;
            const QUrl url(value);
            if (url.isLocalFile()) {
                path = url.toLocalFile();
            }
            if (!QFileInfo(path).isAbsolute()) {
                return { dccV25::DataStatus::InvalidArgs, {},
                         QStringLiteral("wallpaper must be a local path: ") + value };
            }
            if (m_work->checkWallpaperLockStatus()) {
                result.insert(key, QStringLiteral("wallpaper is locked"));
                continue;
            }
            m_work->setBackgroundForMonitor(screen, path);
            result.insert(key, QString());
            continue;
        }

        return { dccV25::DataStatus::InvalidArgs, {}, QStringLiteral("read-only key: ") + key };
    }
    return { dccV25::DataStatus::Ok, result, {} };
}

DCC_FULL_FACTORY_CLASS(PersonalizationInterface)

#include "personalizationinterface.moc"
