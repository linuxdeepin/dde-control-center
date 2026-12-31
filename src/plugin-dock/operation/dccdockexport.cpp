// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dccfactory.h"
#include "operation/dockpluginmodel.h"
#include "operation/dockpluginsortproxymodel.h"
#include <qtypes.h>

#include "dccdockexport.h"

#include <OutputGroupManager.h>
#include <OutputManager.h>
#include <WayQtUtils.h>

#include <algorithm>

#include <QFile>
#include <QIcon>
#include <QDir>
#include <QDBusInterface>
#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QDebug>
#include <QDBusArgument>
#include <QDBusMetaType>

#include <DConfig>
#include <DIconTheme>
#include <DWindowManagerHelper>

// 显示模式定义
#define CUSTOM_MODE 0
#define MERGE_MODE 1
#define EXTEND_MODE 2
#define SINGLE_MODE 3

constexpr auto PLUGIN_ICON_DIR = "/usr/share/dde-dock/icons/dcc-setting";
constexpr auto PLUGIN_ICON_PREFIX = "dcc-";
constexpr auto PLUGIN_ICON_DEFAULT = "dcc_dock_plug_in";

static const QMap<QString, QString> pluginIconMap = {
    {"AiAssistant",    "dcc_dock_assistant"}
    , {"show-desktop",   "dcc_dock_desktop"}
    , {"onboard",        "dcc_dock_keyboard"}
    , {"notifications",  "dcc_dock_notify"}
    , {"shutdown",       "dcc_dock_power"}
    , {"multitasking",   "dcc_dock_task"}
    , {"datetime",       "dcc_dock_time"}
    , {"system-monitor", "dcc_dock_systemmonitor"}
    , {"grand-search",   "dcc_dock_grandsearch"}
    , {"trash",          "dcc_dock_trash"}
    , {"shot-start-plugin",  "dcc_dock_shot_start_plugin"}
};

DGUI_USE_NAMESPACE;

DccDockExport::DccDockExport(QObject *parent)
: QObject(parent)
, m_dockDbusProxy(new DockDBusProxy(this))
, m_pluginModel(new DockPluginModel(this))
, m_sortProxyModel(new DockPluginSortProxyModel(this))
, m_dconfig(Dtk::Core::DConfig::create("org.deepin.dde.shell", "org.deepin.ds.dock.taskmanager", QString(), this))
, m_displayInter(nullptr)
, m_displayMode(EXTEND_MODE)
, m_monitorCount(0)
, m_combineApp(true)
{
    if (m_dconfig && m_dconfig->isValid()) {
        const bool noTaskGrouping = m_dconfig->value("noTaskGrouping", false).toBool();
        m_combineApp = !noTaskGrouping;

        connect(m_dconfig, &Dtk::Core::DConfig::valueChanged, this, [this](const QString &key) {
            if (key == QLatin1String("noTaskGrouping")) {
                const bool noTaskGrouping = m_dconfig->value("noTaskGrouping", false).toBool();
                bool combine = !noTaskGrouping;
                if (m_combineApp != combine) {
                    m_combineApp = combine;
                    Q_EMIT combineAppChanged(m_combineApp);
                }
            }
        });
    }

    initData();
    if (WQt::Utils::isTreeland()) {
        // The plugin loader creates the data object on a worker thread first.
        QMetaObject::invokeMethod(this, &DccDockExport::initTreelandDisplayConnection, Qt::QueuedConnection);
    } else {
        initDisplayModeConnection();
    }

    // 设置排序代理模型的源模型
    m_sortProxyModel->setSourceModel(m_pluginModel);

    connect(m_dockDbusProxy, &DockDBusProxy::pluginVisibleChanged, m_pluginModel, &DockPluginModel::setPluginVisible);
    connect(m_dockDbusProxy, &DockDBusProxy::pluginsChanged, this, &DccDockExport::loadPluginData);
    // if it has no blur effect, dcc do not need to show multitask-view plugin
    connect(DWindowManagerHelper::instance(), &DWindowManagerHelper::hasBlurWindowChanged, this, &DccDockExport::initData);
}

DccDockExport::~DccDockExport()
{
    if (m_displayInter) {
        delete m_displayInter;
        m_displayInter = nullptr;
    }
}

void DccDockExport::initData()
{
    auto dciPaths = DIconTheme::dciThemeSearchPaths();
    dciPaths.push_back(PLUGIN_ICON_DIR);
    DIconTheme::setDciThemeSearchPaths(dciPaths);
    loadPluginData();
}

void DccDockExport::loadPluginData()
{
    QDBusPendingReply<DockItemInfos> pluginInfos = m_dockDbusProxy->plugins();
    auto infos = pluginInfos.value();
    for (auto &info : infos) {
        QString pluginIconStr{};
        if (QFile::exists(QString(PLUGIN_ICON_DIR) + QDir::separator() + PLUGIN_ICON_PREFIX + info.name + ".dci")) {
            pluginIconStr = PLUGIN_ICON_PREFIX + info.name;
        } else if (QFile::exists(QString(PLUGIN_ICON_DIR) + QDir::separator() + info.name + ".dci")) {
            pluginIconStr =  info.name;
        } else if (QFile::exists(info.dcc_icon)) {
            pluginIconStr = info.dcc_icon;
        } else if (pluginIconMap.contains(info.itemKey)) {
            pluginIconStr = pluginIconMap.value(info.itemKey);
        }

        QIcon tmpIcon = QIcon::fromTheme(pluginIconStr);
        if (tmpIcon.isNull()) {
            pluginIconStr = PLUGIN_ICON_DEFAULT;
        }

        info.dcc_icon = pluginIconStr;
    }
    m_pluginModel->resetData(infos);
}

QString DccDockExport::cardIcon(const QString &name) const
{
    return QIcon::hasThemeIcon(name) ? name : QString();
}

bool DccDockExport::combineApp() const
{
    return m_combineApp;
}

void DccDockExport::initDisplayModeConnection()
{
    // 创建DBus接口连接
    m_displayInter = new QDBusInterface("org.deepin.dde.Display1",
                                       "/org/deepin/dde/Display1",
                                       "org.deepin.dde.Display1",
                                       QDBusConnection::sessionBus(),
                                       this);
    
    if (!m_displayInter->isValid()) {
        qWarning() << "Display DBus interface is not valid!";
        return;
    }

    // 获取当前显示模式
    QVariant displayModeVar = m_displayInter->property("DisplayMode");
    if (displayModeVar.isValid()) {
        uchar mode = displayModeVar.toUInt();
        if (m_displayMode != mode) {
            m_displayMode = mode;
            Q_EMIT displayModeChanged();
        }
    }

    QVariant monitorsVar = m_displayInter->property("Monitors");
    if (monitorsVar.isValid()) {
        QList<QDBusObjectPath> monitors;
        if (monitorsVar.userType() == qMetaTypeId<QDBusArgument>()) {
             const QDBusArgument &arg = monitorsVar.value<QDBusArgument>();
             arg >> monitors;
        } else {
             monitors = qvariant_cast<QList<QDBusObjectPath>>(monitorsVar);
        }
        int count = monitors.count();

        if (m_monitorCount != count) {
            m_monitorCount = count;
            Q_EMIT monitorCountChanged();
        }
    }

    QDBusConnection::sessionBus().connect("org.deepin.dde.Display1",
                                       "/org/deepin/dde/Display1",
                                       "org.freedesktop.DBus.Properties",
                                       "PropertiesChanged",
                                       this,
                                       SLOT(onPropertiesChanged(QString,QMap<QString,QVariant>,QStringList)));
}

void DccDockExport::initTreelandDisplayConnection()
{
    m_outputManager = WQt::OutputManager::instance();
    m_outputGroupManager = new WQt::OutputGroupManager(this);

    connect(m_outputManager, &WQt::OutputManager::headAttached, this, [this](WQt::OutputHead *head) {
        connect(head, &WQt::OutputHead::finished, head, &QObject::deleteLater);
        connect(head, &WQt::OutputHead::changed, this, [this](WQt::OutputHead::Property property) {
            if (property == WQt::OutputHead::Enabled)
                updateTreelandDisplayState();
        });
    });
    connect(m_outputManager, &WQt::OutputManager::done, this, [this] {
        m_outputsReady = true;
        updateTreelandDisplayState();
    });
    connect(m_outputManager, &WQt::OutputManager::activeChanged, this, [this] {
        m_outputsReady = false;
        updateTreelandDisplayState();
    });
    connect(m_outputGroupManager, &WQt::OutputGroupManager::activeChanged, this, [this] {
        m_outputGroupsEnumerated = false;
        updateTreelandDisplayState();
    });
    connect(m_outputGroupManager, &WQt::OutputGroupManager::groupsDone, this, [this] {
        m_outputGroupsEnumerated = true;
        updateTreelandDisplayState();
    });
    connect(m_outputGroupManager, &WQt::OutputGroupManager::groupAdded, this, [this](const QString &name) {
        // groupsDone can arrive before the groups obtained with get_group are ready.
        m_pendingOutputGroups.insert(name);
        if (auto *group = m_outputGroupManager->groups().value(name)) {
            connect(group, &WQt::OutputGroup::initialStateDone, this, [this, name] {
                m_pendingOutputGroups.remove(name);
                updateTreelandDisplayState();
            });
            connect(group, &WQt::OutputGroup::removed, group, &QObject::deleteLater);
        }
        updateTreelandDisplayState();
    });
    connect(m_outputGroupManager, &WQt::OutputGroupManager::groupStateChanged, this, &DccDockExport::updateTreelandDisplayState);
    connect(m_outputGroupManager, &WQt::OutputGroupManager::groupRemoved, this, [this](const QString &name) {
        m_pendingOutputGroups.remove(name);
        updateTreelandDisplayState();
    });
}

void DccDockExport::updateTreelandDisplayState()
{
    if (!m_outputManager->isActive() || !m_outputsReady)
        return;

    const auto heads = m_outputManager->heads();
    const int enabledCount = std::count_if(heads.cbegin(), heads.cend(), [](WQt::OutputHead *head) {
        return head->property(WQt::OutputHead::Enabled).toBool();
    });
    if (m_monitorCount != enabledCount) {
        m_monitorCount = enabledCount;
        Q_EMIT monitorCountChanged();
    }

    if (!m_outputGroupManager->isActive() || !m_outputGroupsEnumerated || !m_pendingOutputGroups.isEmpty())
        return;

    const auto groups = m_outputGroupManager->groups();
    const bool mirrored = std::any_of(groups.cbegin(), groups.cend(), [](const WQt::OutputGroup *group) {
        return !group->sourceUuid().isEmpty() && !group->mirrorUuids().isEmpty();
    });
    int mode = EXTEND_MODE;
    if (mirrored)
        mode = MERGE_MODE;
    else if (enabledCount == 1 && heads.size() > 1)
        mode = SINGLE_MODE;

    if (m_displayMode != mode) {
        m_displayMode = mode;
        Q_EMIT displayModeChanged();
    }
}

int DccDockExport::displayMode() const
{
    return m_displayMode;
}

int DccDockExport::monitorCount() const
{
    return m_monitorCount;
}

void DccDockExport::setCombineApp(bool value)
{
    if (m_combineApp == value)
        return;

    m_combineApp = value;

    if (!m_dconfig || !m_dconfig->isValid())
        return;

    const bool noTaskGrouping = !value;
    m_dconfig->setValue("noTaskGrouping", noTaskGrouping);
    Q_EMIT combineAppChanged(m_combineApp);
}

void DccDockExport::onDisplayModeChanged(uint mode)
{
    int newMode = static_cast<int>(mode);
    if (m_displayMode != newMode) {
        m_displayMode = newMode;
        Q_EMIT displayModeChanged();
    }
}

void DccDockExport::onPropertiesChanged(const QString &/*interfaceName*/, const QMap<QString, QVariant> &changedProperties, const QStringList &/*invalidatedProperties*/)
{
    if (changedProperties.contains("DisplayMode")) {
        uint newMode = changedProperties["DisplayMode"].toUInt();
        onDisplayModeChanged(newMode);
    }
    
    if (changedProperties.contains("Monitors")) {
        QVariant monitorsVar = changedProperties["Monitors"];
        QList<QDBusObjectPath> monitors;
        if (monitorsVar.userType() == qMetaTypeId<QDBusArgument>()) {
             const QDBusArgument &arg = monitorsVar.value<QDBusArgument>();
             arg >> monitors;
        } else {
             monitors = qvariant_cast<QList<QDBusObjectPath>>(monitorsVar);
        }
        int count = monitors.count();

        if (m_monitorCount != count) {
            m_monitorCount = count;
            Q_EMIT monitorCountChanged();
        }
    }
}

DCC_FACTORY_CLASS(DccDockExport)

#include "dccdockexport.moc"
