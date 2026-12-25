// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "displaymodule.h"

#include "WayQtUtils.h"
#include "dccfactory.h"
#include "dccscreen.h"
#include "private/concatscreen.h"
#include "private/dccscreen_p.h"
#include "private/displaymodel.h"
#include "private/displaymodule_p.h"
#include "private/displayworker.h"

#include <QDateTime>
#include <QJSValue>
#include <QMetaObject>
#include <QMetaType>
#include <QQuickItem>
#include <QRect>
#include <QRegularExpression>
#include <QThread>

#include <QGuiApplication>
#include <QScreen>

namespace dccV25 {
static const QString DEFAULT_TIME_FORMAT = "hh:mm";

DisplayModulePrivate::DisplayModulePrivate(DisplayModule *parent)
    : q_ptr(parent)
    , m_primary(nullptr)
    , m_maxGlobalScale(1.0)
    , m_screensFormRect(false)
{
    qRegisterMetaType<QHash<Monitor *, QPair<int, int>>>("QHash<Monitor *, QPair<int, int>>");
    m_model = new DisplayModel(q_ptr);
    m_worker = new DisplayWorker(m_model, q_ptr);
    m_scalePositionTimer = new QTimer(q_ptr);
    m_scalePositionTimer->setSingleShot(true);
    m_scalePositionTimer->setInterval(300);
    q_ptr->connect(m_scalePositionTimer, &QTimer::timeout, q_ptr, [this]() {
        if (m_model->displayMode() != EXTEND_MODE) {
            m_pendingScalePosition.clear();
            return;
        }

        const auto monitors = m_model->monitorList();
        for (auto *monitor : m_pendingScalePosition.keys()) {
            if (!monitors.contains(monitor) || !monitor->enable()) {
                m_pendingScalePosition.clear();
                return;
            }
        }

        const auto monitorPosition = m_pendingScalePosition;
        m_pendingScalePosition.clear();
        m_worker->setMonitorPosition(monitorPosition);
    });
}

void DisplayModulePrivate::init()
{
    m_worker->active();
    q_ptr->connect(m_model, &DisplayModel::monitorListChanged, [this]() {
        pruneRemovedMonitors();
        if (WQt::Utils::isTreeland()) {
            m_scalePositionTimer->stop();
            m_pendingScalePosition.clear();
        }
        updateMonitorList();
    });
    q_ptr->connect(m_model, &DisplayModel::primaryScreenChanged, q_ptr, [this]() {
        updatePrimary();
    });
    q_ptr->connect(m_model, &DisplayModel::displayModeChanged, q_ptr, [this]() {
        if (WQt::Utils::isTreeland()) {
            m_scalePositionTimer->stop();
            m_pendingScalePosition.clear();
        }
        if (m_model->switching() && m_model->displayMode() == EXTEND_MODE) {
            m_postTransitionRelayoutRequested = true;
        }
        updateVirtualScreens();
        updateDisplayMode();
    });
    q_ptr->connect(m_model, &DisplayModel::switchingChanged, q_ptr, [this](bool switching) {
        if (!switching) {
            flushPendingPublishes();
            schedulePostTransitionRelayout();
        }
        Q_EMIT q_ptr->switchingChanged();
    });
    q_ptr->connect(m_model, &DisplayModel::virtualOutputChanged, q_ptr, [this]() {
        updateVirtualScreens();
    });
    q_ptr->connect(m_model, &DisplayModel::redshiftVaildChanged, q_ptr, &DisplayModule::colorTemperatureSupportedChanged);
    q_ptr->connect(m_model, &DisplayModel::uiScaleChanged, q_ptr, &DisplayModule::globalScaleChanged);
    q_ptr->connect(m_model, &DisplayModel::minimumBrightnessScaleChanged, q_ptr, &DisplayModule::minimumBrightnessChanged);
    q_ptr->connect(m_model, &DisplayModel::colorTemperatureEnabledChanged, q_ptr, &DisplayModule::colorTemperatureEnabledChanged);
    q_ptr->connect(m_model, &DisplayModel::colorTemperatureChanged, q_ptr, &DisplayModule::colorTemperatureChanged);
    q_ptr->connect(m_model, &DisplayModel::customColorTempTimePeriodChanged, q_ptr, &DisplayModule::customColorTempTimePeriodChanged);
    q_ptr->connect(m_model, &DisplayModel::adjustCCTmodeChanged, q_ptr, &DisplayModule::colorTemperatureModeChanged);
    q_ptr->connect(m_model, &DisplayModel::autoBacklightSupportedChanged, q_ptr, &DisplayModule::autoBacklightSupportedChanged);
    q_ptr->connect(m_model, &DisplayModel::autoBacklightEnabledChanged, q_ptr, &DisplayModule::autoBacklightEnabledChanged);
    q_ptr->connect(m_model, &DisplayModel::builtinMonitorNameChanged, q_ptr, &DisplayModule::builtinMonitorNameChanged);
    q_ptr->connect(m_model, &DisplayModel::concatScreenModeChanged, q_ptr, &DisplayModule::isConcatScreenModeChanged);
    updateMonitorList();
    updatePrimary();
    updateDisplayMode();
    updateConcatScreenMode();
}

void DisplayModulePrivate::flushPendingPublishes()
{
    if (m_pendingScreens) {
        m_pendingScreens = false;
        updateMonitorList();
    }
    if (m_pendingVirtualScreens) {
        m_pendingVirtualScreens = false;
        updateVirtualScreens();
    }
    if (m_pendingPrimary) {
        m_pendingPrimary = false;
        updatePrimary();
    }
    if (m_pendingDisplayMode) {
        m_pendingDisplayMode = false;
        updateDisplayMode();
    }
    if (m_pendingMaxScale) {
        m_pendingMaxScale = false;
        updateMaxGlobalScale();
    }
    if (m_pendingScreensFormRect) {
        m_pendingScreensFormRect = false;
        updateScreensFormRect();
    }
}

// Remove DccScreen wrappers that still reference a Monitor already removed
// from the model; transitions may defer updateMonitorList(), so prune here.
void DisplayModulePrivate::pruneRemovedMonitors()
{
    bool pruned = pruneScreens(m_screens);
    pruned = pruneScreens(m_virtualScreens) || pruned;
    if (!pruned) {
        return;
    }
    if (m_primary && !m_virtualScreens.contains(m_primary)) {
        m_primary = nullptr;
    }
    m_screensPruned = true;
    m_pendingScreens = true;
    m_pendingVirtualScreens = true;
    m_pendingPrimary = true;
    m_pendingDisplayMode = true;
    m_pendingMaxScale = true;
    m_pendingScreensFormRect = true;
}

bool DisplayModulePrivate::pruneScreens(QList<DccScreen *> &screens)
{
    const auto currentMonitors = m_model->monitorList();
    bool pruned = false;
    for (auto it = screens.cbegin(); it != screens.cend();) {
        const auto monitors = DccScreenPrivate::Private(*it)->monitors();
        bool alive = !monitors.isEmpty();
        for (auto *monitor : monitors) {
            if (!currentMonitors.contains(monitor)) {
                alive = false;
                break;
            }
        }
        if (alive) {
            ++it;
        } else {
            pruned = true;
            (*it)->deleteLater();
            it = screens.erase(it);
        }
    }
    return pruned;
}

QMap<QString, QPoint> DisplayModulePrivate::buildNamePositions(const QList<ScreenData *> &screensData)
{
    QMap<QString, QPoint> result;
    const auto positions = buildMonitorPosition(screensData);
    for (auto it = positions.cbegin(); it != positions.cend(); ++it) {
        if (it.key()) {
            result.insert(it.key()->name(), QPoint(it.value().first, it.value().second));
        }
    }
    return result;
}

void DisplayModulePrivate::recordPendingLayout(const QList<ScreenData *> &screensData, const QString &reason)
{
    if (screensData.isEmpty()) {
        return;
    }
    m_pendingLayout.valid = true;
    m_pendingLayout.displayMode = m_model->displayMode();
    m_pendingLayout.positions = buildNamePositions(screensData);
    m_pendingLayout.reason = reason;
}

// Lay out EXTEND-mode screens left-to-right in their current x order, keeping
// each screen adjacent to the previous one (same rule as applyChanged()).
QMap<QString, QPoint> DisplayModulePrivate::computeExtendLayout()
{
    QList<ScreenData *> tmpListItems;
    for (auto obj : m_virtualScreens) {
        if (obj) {
            tmpListItems.append(new ScreenData(obj));
        }
    }
    QMap<QString, QPoint> result;
    if (tmpListItems.size() < 2) {
        qDeleteAll(tmpListItems);
        return result;
    }
    std::sort(tmpListItems.begin(), tmpListItems.end(), [](const ScreenData *item1, const ScreenData *item2) {
        return item1->rect().x() < item2->rect().x();
    });
    int currentX = 0;
    for (auto item : tmpListItems) {
        qreal dx = currentX - item->rect().x();
        item->moveBy(dx, 0);
        currentX += static_cast<int>(item->rect().width());
    }
    const auto positions = buildMonitorPosition(tmpListItems);
    for (auto it = positions.cbegin(); it != positions.cend(); ++it) {
        if (it.key()) {
            result.insert(it.key()->name(), QPoint(it.value().first, it.value().second));
        }
    }
    qDeleteAll(tmpListItems);
    return result;
}

// Replaying a recorded layout or relaying out EXTEND must happen after the
// transition ends; queue it so it never runs inside onWlOutputManagerDone().
void DisplayModulePrivate::schedulePostTransitionRelayout()
{
    if (m_model->switching()) {
        return;
    }
    if (m_pendingLayout.valid) {
        QTimer::singleShot(0, q_ptr, [this]() {
            if (m_model->switching()) {
                return;
            }
            if (m_pendingLayout.valid && m_pendingLayout.displayMode != m_model->displayMode()) {
                m_pendingLayout.valid = false;
                return;
            }
            replayPendingLayout();
        });
        return;
    }
    if (m_postTransitionRelayoutRequested && m_model->displayMode() == EXTEND_MODE) {
        m_postTransitionRelayoutRequested = false;
        const QMap<QString, QPoint> positions = computeExtendLayout();
        if (positions.isEmpty()) {
            return;
        }
        m_pendingLayout.valid = true;
        m_pendingLayout.displayMode = m_model->displayMode();
        m_pendingLayout.positions = positions;
        m_pendingLayout.reason = QStringLiteral("extend-relayout");
        QTimer::singleShot(0, q_ptr, [this]() {
            if (m_model->switching()) {
                return;
            }
            replayPendingLayout();
        });
    }
}

// Replay the latest layout recorded during a transition. Positions are matched
// by monitor name and only applied when the display mode and positions differ.
void DisplayModulePrivate::replayPendingLayout()
{
    if (!m_pendingLayout.valid) {
        return;
    }
    const auto positions = m_pendingLayout.positions;
    const auto recordedMode = m_pendingLayout.displayMode;
    m_pendingLayout.valid = false;
    if (m_model->switching()) {
        m_pendingLayout.valid = true;
        return;
    }
    if (recordedMode != m_model->displayMode()) {
        return;
    }
    QHash<Monitor *, QPair<int, int>> monitorPosition;
    const auto monitors = m_model->monitorList();
    for (auto *monitor : monitors) {
        const QString name = monitor->name();
        if (!positions.contains(name) || !monitor->enable()) {
            continue;
        }
        const QPoint pos = positions.value(name);
        monitorPosition.insert(monitor, QPair<int, int>(pos.x(), pos.y()));
    }
    if (monitorPosition.isEmpty()) {
        return;
    }
    bool same = true;
    for (auto it = monitorPosition.cbegin(); it != monitorPosition.cend(); ++it) {
        if (it.key()->x() != it.value().first || it.key()->y() != it.value().second) {
            same = false;
            break;
        }
    }
    if (same) {
        return;
    }
    m_worker->setMonitorPosition(monitorPosition);
}

bool DisplayModule::switching() const
{
    Q_D(const DisplayModule);
    return d->m_model->switching();
}

void DisplayModule::flushPendingPublishes()
{
    Q_D(DisplayModule);
    d->flushPendingPublishes();
}

void DisplayModulePrivate::updateVirtualScreens()
{
    if (m_model->switching()) {
        m_pendingVirtualScreens = true;
        return;
    }
    bool changed = false;
    const auto virtualOutputs = m_model->virtualOutput();
    QMap<QString, QList<Monitor *>> addScreenMap;

    if (!virtualOutputs.isEmpty()) {
        QMap<QString, Monitor *> nameToMonitor;
        for (auto srcScreen : m_screens) {
            if (!srcScreen->enable())
                continue;
            DccScreenPrivate *screenPrivate = DccScreenPrivate::Private(srcScreen);
            for (auto *mon : screenPrivate->monitors())
                nameToMonitor.insert(mon->name(), mon);
        }

        QSet<Monitor *> grouped;
        for (auto it = virtualOutputs.constBegin(); it != virtualOutputs.constEnd(); ++it) {
            QList<Monitor *> groupMonitors;
            const auto &outputNames = it.value();
            for (const auto &monName : outputNames) {
                if (nameToMonitor.contains(monName)) {
                    groupMonitors << nameToMonitor.value(monName);
                    grouped.insert(nameToMonitor.value(monName));
                }
            }
            if (!groupMonitors.isEmpty())
                addScreenMap.insert(it.key(), groupMonitors);
        }

        for (auto srcScreen : m_screens) {
            if (!srcScreen->enable())
                continue;
            DccScreenPrivate *screenPrivate = DccScreenPrivate::Private(srcScreen);
            for (auto *mon : screenPrivate->monitors()) {
                if (!grouped.contains(mon)) {
                    addScreenMap.insert(mon->name(), { mon });
                }
            }
        }
    } else {
        for (auto srcScreen : m_screens) {
            if (!srcScreen->enable())
                continue;
            DccScreenPrivate *screenPrivate = DccScreenPrivate::Private(srcScreen);
            QRect rect(QPoint(srcScreen->x(), srcScreen->y()), srcScreen->currentResolution());
            QString key = srcScreen->name();
            if (addScreenMap.contains(key)) {
                addScreenMap[key].append(screenPrivate->monitors());
            } else {
                addScreenMap.insert(key, screenPrivate->monitors());
            }
        }
    }
    for (auto it = m_virtualScreens.cbegin(); it != m_virtualScreens.cend();) {
        DccScreenPrivate *screenPrivate = DccScreenPrivate::Private(*it);
        auto screenMonitors = screenPrivate->monitors();
        QString matchedKey;
        for (auto mapIt = addScreenMap.constBegin(); mapIt != addScreenMap.constEnd(); ++mapIt) {
            if (mapIt.value().size() != screenMonitors.size())
                continue;
            bool isSame = true;
            for (auto monitor : mapIt.value()) {
                if (!screenMonitors.contains(monitor)) {
                    isSame = false;
                    break;
                }
            }
            if (isSame) {
                matchedKey = mapIt.key();
                break;
            }
        }
        if (!matchedKey.isEmpty()) {
            addScreenMap.remove(matchedKey);
            it++;
        } else {
            changed = true;
            (*it)->deleteLater();
            it = m_virtualScreens.erase(it);
        }
    }
    for (auto monitors : addScreenMap) {
        changed = true;
        DccScreen *screen = DccScreenPrivate::New(monitors, m_worker, q_ptr);
        q_ptr->connect(screen, &DccScreen::rotateChanged, q_ptr, &DisplayModule::applyChanged, Qt::QueuedConnection);
        q_ptr->connect(screen, &DccScreen::currentModeChanged, q_ptr, &DisplayModule::applyChanged, Qt::QueuedConnection);
        q_ptr->connect(screen, &DccScreen::wallpaperChanged, q_ptr, &DisplayModule::wallpaperChanged);
        q_ptr->connect(screen, &DccScreen::scaleChanged, q_ptr, [this, screen]() {
            updateScale(screen);
        });
        m_virtualScreens << screen;
    }
    if (changed) {
        // 屏幕按类型排序，同类型按名称排序,类型顺序：eDP-DP-DisplayPort-HDMI-DVI-VGA
        static const QStringList c_screenSort({ "vga", "dvi", "hdmi", "displayport", "dp", "edp" });
        std::sort(m_virtualScreens.begin(), m_virtualScreens.end(), [](const DccScreen *screen1, const DccScreen *screen2) {
            int index1 = c_screenSort.indexOf(screen1->name().split('-').first().toLower());
            int index2 = c_screenSort.indexOf(screen2->name().split('-').first().toLower());
            if (index1 != index2) {
                return index1 > index2;
            }
            return screen1->name() < screen2->name();
        });
        updatePrimary();
        Q_EMIT q_ptr->virtualScreensChanged();
    }
    updateScreensFormRect();
}

void DisplayModulePrivate::updateMonitorList()
{
    if (m_model->switching()) {
        m_pendingScreens = true;
        return;
    }
    bool changed = m_screensPruned;
    m_screensPruned = false;
    QList<Monitor *> addMonitorList = m_model->monitorList();
    for (auto it = m_screens.cbegin(); it != m_screens.cend();) {
        Monitor *monitor = DccScreenPrivate::Private(*it)->monitor();
        int index = addMonitorList.indexOf(monitor);
        if (index >= 0) {
            addMonitorList.remove(index);
            it++;
        } else {
            changed = true;
            (*it)->deleteLater();
            it = m_screens.erase(it);
        }
    }
    auto updateVirtualScreensFun = [this]() {
        updateVirtualScreens();
    };
    auto updateMaxGlobalScaleFun = [this]() {
        updateMaxGlobalScale();
    };
    for (auto monitor : addMonitorList) {
        changed = true;
        m_screens << DccScreenPrivate::New({ monitor }, m_worker, q_ptr);
        q_ptr->connect(monitor, &Monitor::xChanged, q_ptr, updateVirtualScreensFun);
        q_ptr->connect(monitor, &Monitor::yChanged, q_ptr, updateVirtualScreensFun);
        q_ptr->connect(monitor, &Monitor::wChanged, q_ptr, updateVirtualScreensFun);
        q_ptr->connect(monitor, &Monitor::hChanged, q_ptr, updateVirtualScreensFun);
        q_ptr->connect(monitor, &Monitor::enableChanged, q_ptr, updateVirtualScreensFun);
        q_ptr->connect(monitor, &Monitor::enableChanged, q_ptr, [this]() {
            updateDisplayMode();
        });
        q_ptr->connect(monitor, &Monitor::currentModeChanged, q_ptr, updateMaxGlobalScaleFun);
        q_ptr->connect(monitor, &Monitor::enableChanged, q_ptr, updateMaxGlobalScaleFun);
    }
    if (changed) {
        std::sort(m_screens.begin(), m_screens.end(), [](const DccScreen *screen1, const DccScreen *screen2) {
            return screen1->name() < screen2->name();
        });
        updateVirtualScreens();
        updateMaxGlobalScale();
        updateDisplayMode();
        updateConcatScreenMode();
        Q_EMIT q_ptr->screensChanged();
    }
}

void DisplayModulePrivate::updatePrimary()
{
    if (m_model->switching()) {
        m_pendingPrimary = true;
        return;
    }
    DccScreen *primary = nullptr;
    for (auto screen : m_virtualScreens) {
        if (m_model->primary() == screen->name()) {
            primary = screen;
            break;
        }
    }
    if (m_primary != primary) {
        m_primary = primary;
        Q_EMIT q_ptr->primaryScreenChanged();
    }
}

void DisplayModulePrivate::updateDisplayMode()
{
    if (m_model->switching()) {
        m_pendingDisplayMode = true;
        return;
    }
    QString displayMode = m_displayMode;
    switch (m_model->displayMode()) {
    case MERGE_MODE:
        displayMode = "MERGE";
        break;
    case EXTEND_MODE:
        displayMode = "EXTEND";
        break;
    case SINGLE_MODE:
        for (auto screen : m_screens) {
            if (screen->enable()) {
                displayMode = screen->name();
                break;
            }
        }
        break;
    default:
        break;
    }
    // 非扩展模式时确保本地模型退出拼接（兼容快捷键等非控制中心触发的模式切换）
    if (m_model->displayMode() != EXTEND_MODE && m_model->isConcatScreenMode()) {
        m_model->setIsConcatScreenMode(false);
        m_worker->setConcatScreenMode(false);
    }

    if (displayMode != m_displayMode) {
        m_displayMode = displayMode;
        Q_EMIT q_ptr->displayModeChanged();
    }
    updateScreensFormRect();
}

void DisplayModulePrivate::updateMaxGlobalScale()
{
    if (m_model->switching()) {
        m_pendingMaxScale = true;
        return;
    }
    qreal maxScale = 3.0;
    for (auto monitor : m_model->monitorList()) {
        if (!monitor->enable()) {
            continue;
        }
        auto tmode = monitor->currentMode();
        if (tmode.width() == 0 || tmode.height() == 0) {
            maxScale = 1.0;
            break;
        }
        qreal maxWScale = tmode.width() / MinScreenWidth;
        qreal maxHScale = tmode.height() / MinScreenHeight;
        maxScale = std::min(maxScale, std::min(maxWScale, maxHScale));
    }
    if (maxScale < 1.0) {
        maxScale = 1.0;
    }
    if (m_maxGlobalScale != maxScale) {
        m_maxGlobalScale = maxScale;
        Q_EMIT q_ptr->maxGlobalScaleChanged();
    }
}

void DisplayModulePrivate::updateScreensFormRect()
{
    if (m_model->switching()) {
        m_pendingScreensFormRect = true;
        return;
    }
    QList<DccScreen *> screens = enabledScreens();
    bool isRect = false;
    if (screens.size() >= 2) {
        QList<QRectF> rects;
        for (auto s : screens) {
            rects << QRectF(s->x(), s->y(), s->width(), s->height());
        }
        QRectF bounding = rects[0];
        qreal totalArea = rects[0].width() * rects[0].height();
        for (int i = 1; i < rects.size(); ++i) {
            bounding = bounding.united(rects[i]);
            totalArea += rects[i].width() * rects[i].height();
        }
        isRect = qFuzzyCompare(bounding.width() * bounding.height(), totalArea);
    }
    if (m_screensFormRect != isRect) {
        m_screensFormRect = isRect;
        Q_EMIT q_ptr->screensFormRectChanged();
    }
}

void DisplayModulePrivate::updateConcatScreenMode()
{
    m_worker->updateConcatScreenMode();
}

void DisplayModulePrivate::setConcatScreenMode(bool enable)
{
    m_worker->setConcatScreenMode(enable);
}

DccScreen *DisplayModulePrivate::primary() const
{
    return m_primary;
}

QList<DccScreen *> DisplayModulePrivate::enabledScreens() const
{
    QList<DccScreen *> result;
    for (auto s : m_screens) {
        if (s->enable()) {
            result << s;
        }
    }
    return result;
}

QString DisplayModulePrivate::displayMode() const
{
    return m_displayMode;
}

void DisplayModulePrivate::setScreenPosition(const QList<ScreenData *> &screensData)
{
    if (m_model->switching()) {
        recordPendingLayout(screensData, QStringLiteral("setScreenPosition"));
        return;
    }
    m_worker->setMonitorPosition(buildMonitorPosition(screensData));
}

QHash<Monitor *, QPair<int, int>> DisplayModulePrivate::buildMonitorPosition(const QList<ScreenData *> &screensData)
{
    QHash<Monitor *, QPair<int, int>> monitorPosition;
    int lstX = 1000000, lstY = 1000000;
    for (auto item : screensData) {
        if (lstX > qRound(item->rect().x())) {
            lstX = qRound(item->rect().x());
        }
        if (lstY > qRound(item->rect().y())) {
            lstY = qRound(item->rect().y());
        }
        DccScreenPrivate *screenPrivate = DccScreenPrivate::Private(item->screen());
        for (auto monitor : screenPrivate->monitors()) {
            monitorPosition.insert(monitor, QPair<int, int>(qRound(item->rect().x()), qRound(item->rect().y())));
        }
    }

    for (auto &&pos : monitorPosition) {
        pos = QPair<int, int>(pos.first - lstX, pos.second - lstY);
    }
    for (auto it = monitorPosition.cbegin(); it != monitorPosition.cend(); ++it) {
        qDebug() << "applySettings 处理之后:" << it.key()->name() << it.value() << it.key()->w() << it.key()->h();
    }
    return monitorPosition;
}

void DisplayModulePrivate::updateScale(DccScreen *item)
{
    if (!item || m_model->displayMode() != EXTEND_MODE) {
        return;
    }
    QList<ScreenData *> tmpListItems;
    ScreenData *pwItem = nullptr;
    for (auto obj : m_virtualScreens) {
        if (obj) {
            ScreenData *tmpItem = new ScreenData(obj);
            tmpListItems.append(tmpItem);
            if (obj == item) {
                pwItem = tmpItem;
            }
        }
    }
    if (tmpListItems.size() < 2 || !pwItem) {
        qDeleteAll(tmpListItems);
        return;
    }
    ConcatScreen *concatScreen = new ConcatScreen(tmpListItems, pwItem);
    concatScreen->executemultiScreenAlgo(true);
    delete concatScreen;

    auto monitorPosition = buildMonitorPosition(tmpListItems);
    if (m_model->switching()) {
        recordPendingLayout(tmpListItems, QStringLiteral("updateScale"));
        qDeleteAll(tmpListItems);
        return;
    }
    m_worker->updateMonitorPosition(monitorPosition);
    qDeleteAll(tmpListItems);
    if (WQt::Utils::isTreeland()) {
        m_pendingScalePosition = monitorPosition;
        m_scalePositionTimer->start();
    } else {
        QTimer::singleShot(300, q_ptr, [this, monitorPosition] {
            m_worker->setMonitorPosition(monitorPosition);
        });
    }
}

DisplayModule::DisplayModule(QObject *parent)
    : QObject(parent)
    , d_ptrDisplayModule(new DisplayModulePrivate(this))
{
}

DisplayModule::~DisplayModule() { }

QList<DccScreen *> DisplayModule::virtualScreens() const
{
    Q_D(const DisplayModule);
    return d->m_virtualScreens;
}

QList<DccScreen *> DisplayModule::screens() const
{
    Q_D(const DisplayModule);
    return d->m_screens;
}

DccScreen *DisplayModule::primaryScreen() const
{
    Q_D(const DisplayModule);
    return d->primary();
}

void DisplayModule::setPrimaryScreen(DccScreen *primary)
{
    Q_D(DisplayModule);
    d->m_worker->setPrimary(primary->name());
}

QString DisplayModule::displayMode() const
{
    Q_D(const DisplayModule);
    return d->displayMode();
}

void DisplayModule::setDisplayMode(const QString &mode)
{
    if (switching()) {
        return;
    }
    int modeType = SINGLE_MODE;
    QString name;
    if (mode == "MERGE") {
        modeType = MERGE_MODE;
    } else if (mode == "EXTEND") {
        modeType = EXTEND_MODE;
    } else {
        modeType = SINGLE_MODE;
        name = mode;
    }
    Q_D(DisplayModule);

    if (d->m_model->isConcatScreenMode() && modeType != EXTEND_MODE) {
        d->m_model->setIsConcatScreenMode(false);
        d->m_worker->setConcatScreenMode(false);
    }
    d->m_worker->switchMode(modeType, name);
}

bool DisplayModule::isX11() const
{
    return !WQt::Utils::isTreeland();
}

qreal DisplayModule::globalScale() const
{
    Q_D(const DisplayModule);
    return d->m_model->uiScale();
}

void DisplayModule::setGlobalScale(qreal scale)
{
    Q_D(DisplayModule);
    d->m_worker->setUiScale(scale);
}

qreal DisplayModule::maxGlobalScale() const
{
    Q_D(const DisplayModule);
    return d->m_maxGlobalScale;
}

qreal DisplayModule::minimumBrightness() const
{
    Q_D(const DisplayModule);
    return d->m_model->minimumBrightnessScale();
}

bool DisplayModule::colorTemperatureSupported() const
{
    Q_D(const DisplayModule);
    // Treeland uses its own color-control protocol instead of the daemon gamma path.
    return WQt::Utils::isTreeland() || d->m_model->redshiftIsValid();
}

bool DisplayModule::colorTemperatureEnabled() const
{
    Q_D(const DisplayModule);
    return d->m_model->colorTemperatureEnabled();
}

void DisplayModule::setColorTemperatureEnabled(bool enabled)
{
    Q_D(DisplayModule);
    if (colorTemperatureEnabled() != enabled)
        d->m_worker->setColorTemperatureEnabled(enabled);
}

int DisplayModule::colorTemperatureMode() const
{
    Q_D(const DisplayModule);
    switch (d->m_model->adjustCCTMode()) { // 0 禁用 1 日落到日出 2 全天 3 自定义
    case 1:
        return 1; // 日落到日出
    case 3:
        return 2; // 自定义
    default:
        break;
    }
    return 0; // 全天
}

void DisplayModule::setColorTemperatureMode(int mode)
{
    int ccMode = 2;
    switch (mode) {
    case 1:
        ccMode = 1;
        break;
    case 2:
        ccMode = 3;
    default:
        break;
    }
    Q_D(DisplayModule);
    d->m_worker->SetMethodAdjustCCT(ccMode);
}

int DisplayModule::colorTemperature() const
{
    Q_D(const DisplayModule);
    return d->m_model->colorTemperature();
}

void DisplayModule::setColorTemperature(int pos)
{
    Q_D(DisplayModule);
    if (d->m_model->colorTemperature() != pos) {
        d->m_worker->setColorTemperature(pos);
    }
}

QString DisplayModule::customColorTempTimePeriod() const
{
    Q_D(const DisplayModule);
    QString timePeriod = d->m_model->customColorTempTimePeriod();

    QRegularExpression re("^((2[0-3]|[01][0-9]):[0-5][0-9])-((2[0-3]|[01][0-9]):[0-5][0-9])$");
    if (!re.match(timePeriod).hasMatch()) {
        timePeriod = "22:00-07:00";
    }
    return timePeriod;
}

void DisplayModule::setCustomColorTempTimePeriod(const QString &timePeriod)
{
    QString oldTimePeriod = customColorTempTimePeriod();
    if (oldTimePeriod == timePeriod) {
        return;
    }
    const QRegularExpression re("^((2[0-3]|[01][0-9]):[0-5][0-9])-((2[0-3]|[01][0-9]):[0-5][0-9])$");
    QRegularExpressionMatch match = re.match(timePeriod);
    if (!match.hasMatch()) {
        return;
    }
    QTime startTime = QTime::fromString(match.captured(1), "hh:mm");
    QTime endTime = QTime::fromString(match.captured(3), "hh:mm");
    // 计算时间差（秒），自动处理跨天情况
    int dSecs = startTime.secsTo(endTime);
    if (dSecs < 0) {
        dSecs += 86400; // 加上一天的秒数
    }
    // 确保最小时间差为5分钟
    const int MIN_DURATION = 300;
    if (dSecs == 0) {
        QRegularExpressionMatch oldMatch = re.match(oldTimePeriod);
        if (!oldMatch.hasMatch()) {
            return;
        }
        dSecs = (oldMatch.captured(1) <= oldMatch.captured(3)) ? MIN_DURATION : -MIN_DURATION;
    } else if (dSecs < MIN_DURATION) {
        dSecs = MIN_DURATION;
    } else {
        // 反向计算时间差
        dSecs = endTime.secsTo(startTime);
        if (dSecs < 0) {
            dSecs += 86400;
        }
        // 处理反向时间差
        dSecs = (dSecs < MIN_DURATION) ? -MIN_DURATION : 0;
    }
    if (dSecs != 0) {
        QRegularExpressionMatch oldMatch = re.match(oldTimePeriod);
        if (!oldMatch.hasMatch()) {
            return;
        }
        QTime oldStartTime = QTime::fromString(oldMatch.captured(1), "hh:mm");
        if (oldStartTime == startTime) {
            startTime = endTime.addSecs(-dSecs);
        } else {
            endTime = startTime.addSecs(dSecs);
        }
    }

    Q_D(DisplayModule);
    d->m_worker->setCustomColorTempTimePeriod(startTime.toString(DEFAULT_TIME_FORMAT) + "-" + endTime.toString(DEFAULT_TIME_FORMAT));
}

bool DisplayModule::autoBacklightSupported() const
{
    Q_D(const DisplayModule);
    return d->m_model->autoBacklightSupported();
}

bool DisplayModule::autoBacklightEnabled() const
{
    Q_D(const DisplayModule);
    return d->m_model->autoBacklightEnabled();
}

void DisplayModule::setAutoBacklightEnabled(bool enabled)
{
    Q_D(DisplayModule);
    if (autoBacklightEnabled() != enabled) {
        Q_EMIT d->m_model->requestSetAutoBacklightEnable(enabled);
    }
}

QString DisplayModule::builtinMonitorName() const
{
    Q_D(const DisplayModule);
    return d->m_model->builtinMonitorName();
}

bool DisplayModule::screensFormRect() const
{
    Q_D(const DisplayModule);
    return d->m_screensFormRect;
}

bool DisplayModule::isConcatScreenMode() const
{
    Q_D(const DisplayModule);
    return d->m_model->isConcatScreenMode();
}

void DisplayModule::setConcatScreenMode(bool enable)
{
    Q_D(DisplayModule);
    d->setConcatScreenMode(enable);
}

void DisplayModule::saveChanges()
{
    Q_D(DisplayModule);
    d->m_worker->saveChanges();
}

void DisplayModule::resetBackup()
{
    Q_D(DisplayModule);
    d->m_worker->resetBackup();
}

void DisplayModule::adsorptionScreen(QList<QObject *> listItems, QObject *pw, qreal scale)
{
    if (switching()) {
        return;
    }
    QQuickItem *tmpPw = dynamic_cast<QQuickItem *>(pw);
    if (!tmpPw) {
        return;
    }
    QList<ScreenData *> tmpListItems;
    ScreenData *pwItem = nullptr;
    for (auto obj : listItems) {
        QQuickItem *tmpObj = dynamic_cast<QQuickItem *>(obj);
        if (tmpObj) {
            ScreenData *item = new ScreenData(tmpObj, scale);
            tmpListItems.append(item);
            if (tmpObj == pw) {
                pwItem = item;
            }
        }
    }
    if (tmpListItems.isEmpty()) {
        return;
    }
    ConcatScreen *concatScreen = new ConcatScreen(tmpListItems, pwItem);
    concatScreen->adsorption();
    delete concatScreen;
    qDeleteAll(tmpListItems);
}

void DisplayModule::executemultiScreenAlgo(QList<QObject *> listItems, QObject *pw, qreal scale)
{
    if (switching()) {
        return;
    }
    QQuickItem *tmpPw = dynamic_cast<QQuickItem *>(pw);
    if (!tmpPw) {
        return;
    }
    QList<ScreenData *> tmpListItems;
    ScreenData *pwItem = nullptr;
    for (auto obj : listItems) {
        QQuickItem *tmpObj = dynamic_cast<QQuickItem *>(obj);
        if (tmpObj) {
            ScreenData *item = new ScreenData(tmpObj, scale);
            tmpListItems.append(item);
            if (tmpObj == pw) {
                pwItem = item;
            }
        }
    }
    if (tmpListItems.size() < 2 || !pwItem) {
        qDeleteAll(tmpListItems);
        return;
    }
    ConcatScreen *concatScreen = new ConcatScreen(tmpListItems, pwItem);
    concatScreen->executemultiScreenAlgo(true);
    delete concatScreen;
    qDeleteAll(tmpListItems);
}

void DisplayModule::applySettings(QList<QObject *> listItems, qreal scale)
{
    QList<ScreenData *> tmpListItems;
    for (auto obj : listItems) {
        QQuickItem *tmpObj = dynamic_cast<QQuickItem *>(obj);
        if (tmpObj) {
            ScreenData *item = new ScreenData(tmpObj, scale);
            tmpListItems.append(item);
        }
    }
    Q_D(DisplayModule);
    if (switching()) {
        d->recordPendingLayout(tmpListItems, QStringLiteral("applySettings"));
        qDeleteAll(tmpListItems);
        return;
    }
    d->setScreenPosition(tmpListItems);
    qDeleteAll(tmpListItems);
}

void DisplayModule::applyChanged()
{
    Q_D(DisplayModule);
    if (!d->m_model->monitorModeChanging()) {
        return;
    }
    d->m_model->setmodeChanging(false);
    DccScreen *tmpPw = qobject_cast<DccScreen *>(sender());
    if (!tmpPw || d_ptrDisplayModule->m_model->displayMode() != EXTEND_MODE) {
        return;
    }
    // Fix BUG-345219: Adjust position to keep displays adjacent when resolution changes, without reordering
    // Sort by current x-coordinate to preserve user-adjusted order
    QList<ScreenData *> tmpListItems;
    for (auto obj : virtualScreens()) {
        if (obj) {
            ScreenData *item = new ScreenData(obj);
            tmpListItems.append(item);
        }
    }
    if (tmpListItems.size() < 2) {
        qDeleteAll(tmpListItems);
        return;
    }
    // Sort by x-coordinate to preserve user-adjusted order
    std::sort(tmpListItems.begin(), tmpListItems.end(), [](const ScreenData *item1, const ScreenData *item2) {
        return item1->rect().x() < item2->rect().x();
    });
    // Arrange from left to right, keeping displays adjacent
    int currentX = 0;
    for (auto item : tmpListItems) {
        qreal dx = currentX - item->rect().x();
        item->moveBy(dx, 0);
        currentX += static_cast<int>(item->rect().width());
    }
    if (d->m_model->switching()) {
        d->recordPendingLayout(tmpListItems, QStringLiteral("applyChanged"));
        qDeleteAll(tmpListItems);
        return;
    }
    d->setScreenPosition(tmpListItems);
    qDeleteAll(tmpListItems);
}

void DisplayModule::initialized()
{
}

void DisplayModule::active()
{
    if (m_dataActive) {
        return;
    }
    m_dataActive = true;
    Q_D(DisplayModule);
    d->init();
    connect(d->m_model, &DisplayModel::monitorListChanged, this, [this, d]() {
        refreshMonitorConnections();
        Q_EMIT propertiesChanged({ { QStringLiteral("monitors"), monitorNames() } });
        if (!d->m_model->monitorList().isEmpty()) {
            Q_EMIT dataReady();
        }
    });
    refreshMonitorConnections();
    if (!d->m_model->monitorList().isEmpty()) {
        Q_EMIT dataReady();
    }
}

void DisplayModule::deactive()
{
    m_dataActive = false;
}

void DisplayModule::refreshMonitorConnections()
{
    Q_D(DisplayModule);
    const auto monitors = d->m_model->monitorList();
    for (Monitor *monitor : monitors) {
        if (m_observedMonitors.contains(monitor)) {
            continue;
        }
        m_observedMonitors.insert(monitor);
        connect(monitor, &Monitor::brightnessChanged, this, [this, monitor](double value) {
            if (!m_dataActive) {
                return;
            }
            Q_EMIT propertiesChanged({ { QStringLiteral("brightness@") + monitor->name(), value } });
        });
        connect(monitor, &QObject::destroyed, this, [this, monitor]() {
            m_observedMonitors.remove(monitor);
        });
    }
}

QStringList DisplayModule::monitorNames() const
{
    QStringList names;
    for (const QScreen *screen : QGuiApplication::screens()) {
        if (!screen->name().isEmpty() && !names.contains(screen->name())) {
            names.append(screen->name());
        }
    }
    if (names.isEmpty()) {
        Q_D(const DisplayModule);
        for (Monitor *monitor : d->m_model->monitorList()) {
            names.append(monitor->name());
        }
    }
    return names;
}

Monitor *DisplayModule::findMonitor(const QString &name) const
{
    Q_D(const DisplayModule);
    for (Monitor *monitor : d->m_model->monitorList()) {
        if (monitor->name() == name) {
            return monitor;
        }
    }
    return nullptr;
}

Monitor *DisplayModule::primaryMonitor() const
{
    Q_D(const DisplayModule);
    if (const QScreen *screen = QGuiApplication::primaryScreen()) {
        if (Monitor *monitor = findMonitor(screen->name())) {
            return monitor;
        }
    }
    if (Monitor *monitor = d->m_model->primaryMonitor()) {
        return monitor;
    }
    for (Monitor *monitor : d->m_model->monitorList()) {
        if (monitor->canBrightness()) {
            return monitor;
        }
    }
    return nullptr;
}

dccV25::DataReply DisplayModule::get(const QVariantMap &param, const QString &caller)
{
    Q_UNUSED(caller)

    if (param.contains(QStringLiteral("keys"))) {
        return { dccV25::DataStatus::Ok,
                 { { QStringLiteral("keys"), QStringList { QStringLiteral("brightness@<monitor>"),
                                                           QStringLiteral("monitors") } } },
                 {} };
    }
    if (param.isEmpty()) {
        return { dccV25::DataStatus::InvalidArgs, {}, QStringLiteral("empty request") };
    }
    if (!m_dataActive) {
        return { dccV25::DataStatus::NotReady, {}, QStringLiteral("backend not started") };
    }

    QVariantMap result;
    for (auto it = param.cbegin(); it != param.cend(); ++it) {
        const QString &key = it.key();
        if (key == QStringLiteral("monitors")) {
            result.insert(key, monitorNames());
            continue;
        }

        Monitor *monitor = nullptr;
        if (key == QStringLiteral("brightness")) {
            monitor = primaryMonitor();
        } else if (key.startsWith(QStringLiteral("brightness@"))) {
            const QString name = key.mid(QStringLiteral("brightness@").size());
            if (name.isEmpty()) {
                return { dccV25::DataStatus::InvalidArgs, {}, QStringLiteral("empty monitor name") };
            }
            monitor = findMonitor(name);
            if (!monitor) {
                return { dccV25::DataStatus::InvalidArgs, {},
                         QStringLiteral("unknown monitor: ") + name };
            }
        } else {
            return { dccV25::DataStatus::InvalidArgs, {}, QStringLiteral("unknown key: ") + key };
        }

        if (!monitor) {
            return { dccV25::DataStatus::NotReady, {}, QStringLiteral("monitor data not ready") };
        }
        result.insert(key, monitor->canBrightness() ? QVariant(monitor->brightness())
                                                    : QVariant(QString()));
    }
    return { dccV25::DataStatus::Ok, result, {} };
}

dccV25::DataReply DisplayModule::set(const QVariantMap &param, const QString &caller)
{
    Q_UNUSED(caller)

    if (param.isEmpty()) {
        return { dccV25::DataStatus::InvalidArgs, {}, QStringLiteral("empty request") };
    }
    if (!m_dataActive) {
        return { dccV25::DataStatus::NotReady, {}, QStringLiteral("backend not started") };
    }

    QVariantMap result;
    for (auto it = param.cbegin(); it != param.cend(); ++it) {
        const QString &key = it.key();
        if (key == QStringLiteral("keys") || key == QStringLiteral("monitors")) {
            return { dccV25::DataStatus::InvalidArgs, {}, QStringLiteral("read-only key: ") + key };
        }

        Monitor *monitor = nullptr;
        if (key == QStringLiteral("brightness")) {
            monitor = primaryMonitor();
        } else if (key.startsWith(QStringLiteral("brightness@"))) {
            const QString name = key.mid(QStringLiteral("brightness@").size());
            if (name.isEmpty()) {
                return { dccV25::DataStatus::InvalidArgs, {}, QStringLiteral("empty monitor name") };
            }
            monitor = findMonitor(name);
            if (!monitor) {
                return { dccV25::DataStatus::InvalidArgs, {},
                         QStringLiteral("unknown monitor: ") + name };
            }
        } else {
            return { dccV25::DataStatus::InvalidArgs, {}, QStringLiteral("unknown key: ") + key };
        }

        const QVariant value = it.value();
        if (value.typeId() != QMetaType::Double && value.typeId() != QMetaType::Float
                && value.typeId() != QMetaType::Int) {
            return { dccV25::DataStatus::InvalidArgs, {},
                     QStringLiteral("brightness must be a number: ") + key };
        }
        const double brightness = value.toDouble();
        if (!qIsFinite(brightness) || brightness < 0.0 || brightness > 1.0) {
            return { dccV25::DataStatus::InvalidArgs, {},
                     QStringLiteral("brightness out of range: ") + key };
        }
        if (!monitor) {
            return { dccV25::DataStatus::NotReady, {}, QStringLiteral("monitor data not ready") };
        }
        if (!monitor->canBrightness()) {
            result.insert(key, QStringLiteral("monitor does not support brightness"));
            continue;
        }

        Q_D(DisplayModule);
        d->m_worker->setMonitorBrightness(monitor, brightness);
        result.insert(key, QString());
    }
    return { dccV25::DataStatus::Ok, result, {} };
}

DCC_FULL_FACTORY_CLASS(DisplayModule)

} // namespace dccV25

#include "displaymodule.moc"
