// SPDX-FileCopyrightText: 2018 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "displayworker.h"

#include "displaymodel.h"
#include "wallpaperthumbnailutils.h"

#include <OutputManager.h>
#include <TreeLandOutputManager.h>
#include <OutputGroupManager.h>
#include <WallpaperManager.h>
#include <TreelandOutputUuidHead.h>
#include <WayQtUtils.h>
#include <dconfig.h>

#include <QDateTime>
#include <QDBusPendingCallWatcher>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPointer>
#include <QScreen>
#include <QXmlStreamReader>
#include <QtConcurrent/QtConcurrent>

Q_LOGGING_CATEGORY(DdcDisplayWorker, "dcc-display-worker")

const QString DisplayInterface("org.deepin.dde.Display1");
static const QString EyeProtectionConfig = "/usr/share/dde-wloutput-daemon/eyeprotection.xml";
static const QString SysLiveWallpaperDir = "/usr/share/wallpapers/deepin-livewallpapers";

static const QStringList videoSuffixes = { "mp4", "mov", "avi", "webm", "mkv" };

static bool isVideoFile(const QString &path)
{
    return videoSuffixes.contains(QFileInfo(path).suffix().toLower());
}

static constexpr uint32_t WallpaperSourceTypeVideo = 1;

// Treeland reports the same output name through wlr-output-management and
// xdg-output, so QScreen::name() is the identity shared with Monitor.
static bool isSameOutput(dccV25::Monitor *monitor, QScreen *screen)
{
    if (!monitor || !screen)
        return false;

    return monitor->name() == screen->name();
}

Q_DECLARE_METATYPE(QList<QDBusObjectPath>)
using namespace dccV25;

DisplayWorker::DisplayWorker(DisplayModel *model, QObject *parent, bool isSync)
    : QObject(parent)
    , m_model(model)
    , m_displayInter(new DisplayDBusProxy(this))
    , m_updateScale(false)
    , m_timer(new QTimer(this))
    , m_dconfig(DTK_CORE_NAMESPACE::DConfig::create("org.deepin.dde.control-center", QStringLiteral("org.deepin.dde.control-center.display"), QString(), this))
    , m_displayDConf(DTK_CORE_NAMESPACE::DConfig::create("org.deepin.dde.daemon", QStringLiteral("org.deepin.Display"), QString(), this))
    , m_tcMaxValue(6500)
    , m_tcMinValue(2000)
    , m_defaultMode(3500)
{
    m_model->setSwitching(false);
    // NOTE: what will it be used?
    Q_UNUSED(isSync)
    m_timer->setSingleShot(true);
    m_timer->setInterval(200);
    m_transitionTimer = new QTimer(this);
    m_transitionTimer->setSingleShot(true);
    m_transitionTimer->setInterval(8000);
    connect(m_transitionTimer, &QTimer::timeout, this, [this]() {
        if (!m_pendingSwitch.active)
            return;
        if (m_pendingSwitch.applySucceeded) {
            commitTransition(QStringLiteral("timeout"));
            return;
        }
        if (m_pendingSwitch.applyStarted) {
            return;
        }
        continueSwitchMode(m_pendingSwitch.mode, m_pendingSwitch.name);
    });
    initCTMData();
    if (m_displayDConf && m_displayDConf->keyList().contains("defaultTemperatureManual")){
        m_defaultMode = m_displayDConf->value("defaultTemperatureManual").toInt();
    }

    if (WQt::Utils::isTreeland()) {
        QMetaObject::invokeMethod(this, "initTreeland", Qt::QueuedConnection);
    } else {
        connect(m_displayInter, &DisplayDBusProxy::WallpaperURlsChanged, this, &DisplayWorker::updateWallpaper);
        connect(m_displayInter, &DisplayDBusProxy::WorkspaceSwitched, this, &DisplayWorker::updateWallpaper);
        connect(m_displayInter, &DisplayDBusProxy::MonitorsChanged, this, &DisplayWorker::onMonitorListChanged);
        connect(m_displayInter, &DisplayDBusProxy::BrightnessChanged, this, &DisplayWorker::onMonitorsBrightnessChanged);
        connect(m_displayInter, &DisplayDBusProxy::BrightnessChanged, model, &DisplayModel::setBrightnessMap);
        connect(m_displayInter, &DisplayDBusProxy::TouchscreensV2Changed, model, &DisplayModel::setTouchscreenList);
        connect(m_displayInter, &DisplayDBusProxy::TouchMapChanged, model, &DisplayModel::setTouchMap);
        connect(m_displayInter, &DisplayDBusProxy::ScreenHeightChanged, model, &DisplayModel::setScreenHeight);
        connect(m_displayInter, &DisplayDBusProxy::ScreenWidthChanged, model, &DisplayModel::setScreenWidth);
        connect(m_displayInter, &DisplayDBusProxy::DisplayModeChanged, model, &DisplayModel::setDisplayMode);
        connect(m_displayInter, &DisplayDBusProxy::MaxBacklightBrightnessChanged, model, &DisplayModel::setmaxBacklightBrightness);
        connect(m_displayInter, &DisplayDBusProxy::SupportColorTemperatureChanged, model, &DisplayModel::setRedshiftIsValid);
        connect(m_displayInter, &DisplayDBusProxy::ColorTemperatureEnabledChanged, model, &DisplayModel::setColorTemperatureEnabled);
        connect(m_displayInter, &DisplayDBusProxy::ColorTemperatureModeChanged, model, &DisplayModel::setAdjustCCTmode);
        connect(m_displayInter, &DisplayDBusProxy::ColorTemperatureManualChanged, this, [this](int kelvin) {
            m_model->setColorTemperature(toColorTempPos(kelvin));
        });
        connect(m_displayInter, &DisplayDBusProxy::CustomColorTempTimePeriodChanged, model, &DisplayModel::setCustomColorTempTimePeriod);
        connect(m_displayInter, static_cast<void (DisplayDBusProxy::*)(const QString &) const>(&DisplayDBusProxy::PrimaryChanged), model, &DisplayModel::setPrimary);

        // concat screen
        connect(m_displayInter, &DisplayDBusProxy::ConcatScreenChanged, model, &DisplayModel::setIsConcatScreenMode);

        // display redSfit/autoLight
        connect(m_displayInter, &DisplayDBusProxy::HasAmbientLightSensorChanged, m_model, &DisplayModel::autoLightAdjustVaildChanged);
        connect(m_timer, &QTimer::timeout, this, [this] {
            m_displayInter->ApplyChanges().waitForFinished();
            m_displayInter->Save().waitForFinished();
        });
    }

    connect(this, &DisplayWorker::videoThumbnailReady, this, [this](const QString &videoPath, const QString &thumbnailPath) {
        const auto monitors = m_videoWallpaperMonitors.take(videoPath);
        if (thumbnailPath.isEmpty())
            return;

        for (const auto &monitor : monitors) {
            if (monitor && monitor->wallpaper() == videoPath)
                monitor->setWallpaper(thumbnailPath);
        }
    });
}

DisplayWorker::~DisplayWorker()
{
    qDeleteAll(m_monitors.keys());
    qDeleteAll(m_monitors.values());
}

void DisplayWorker::initTreeland()
{
    // treeland协议需要在主线程中初始化
    // 这些扩展通过 Qt Wayland 平台插件已有的 wl_registry 绑定，
    // 控制中心不再自建 registry
    m_outputMgr = WQt::OutputManager::instance();
    connect(m_outputMgr, &WQt::OutputManager::activeChanged, this, &DisplayWorker::onOutputManagerActive);

    m_treelandOutputMgr = new WQt::TreeLandOutputManager(this);
    connect(m_treelandOutputMgr, &WQt::TreeLandOutputManager::activeChanged, this, &DisplayWorker::onTreeLandOutputManagerActive);
    connect(m_treelandOutputMgr, &WQt::TreeLandOutputManager::primaryOutputChanged, this, &DisplayWorker::updatePrimaryOutput);

    m_uuidHeadMgr = new WQt::TreelandOutputUuidHead(this);
    connect(m_uuidHeadMgr, &WQt::TreelandOutputUuidHead::uuidChanged, this, &DisplayWorker::onUuidChanged);
    connect(m_uuidHeadMgr, &WQt::TreelandOutputUuidHead::activeChanged, this, &DisplayWorker::onUuidHeadMgrActive);

    m_outputGroupMgr = new WQt::OutputGroupManager(this);
    connect(m_outputGroupMgr, &WQt::OutputGroupManager::activeChanged, this, &DisplayWorker::onOutputGroupManagerActive);
    // Push-based model: bind triggers group_added/groups_done automatically,
    // no polling or getVirtualOutputList() needed. Bound once here rather than
    // on activeChanged so a compositor reconnect cannot duplicate handlers.
    connect(m_outputGroupMgr, &WQt::OutputGroupManager::groupAdded, this, &DisplayWorker::onGroupAdded, Qt::UniqueConnection);
    connect(m_outputGroupMgr, &WQt::OutputGroupManager::groupsDone, this, &DisplayWorker::onOutputGroupsChanged);
    connect(m_outputGroupMgr, &WQt::OutputGroupManager::groupRemoved, this, &DisplayWorker::onGroupRemoved, Qt::UniqueConnection);
    connect(m_outputGroupMgr, &WQt::OutputGroupManager::groupStateChanged, this, &DisplayWorker::onOutputGroupsChanged);

    m_wallpaperMgr = new WQt::WallpaperManager(this);
    connect(m_wallpaperMgr, &WQt::WallpaperManager::activeChanged, this, &DisplayWorker::onWallpaperManagerActive);

    // wl_output 的生命周期由 Qt 平台插件维护，跟随 QScreen 即可
    connect(qApp, &QGuiApplication::screenAdded, this, &DisplayWorker::screenAdded);
    connect(qApp, &QGuiApplication::screenRemoved, this, &DisplayWorker::screenRemoved);
    for (auto *screen : QGuiApplication::screens())
        screenAdded(screen);
}

DisplayModel *DisplayWorker::model() const
{
    return m_model;
}

void DisplayWorker::active()
{
    // The slider and both display backends use the same configured lower bound.
    bool valid = false;
    const double minimum = m_dconfig->value("minBrightnessValue", 0.1).toDouble(&valid);
    m_model->setMinimumBrightnessScale(valid ? minimum : 0.1);

    if (!WQt::Utils::isTreeland()) {
        //    m_model->setAllowEnableMultiScaleRatio(
        //        valueByQSettings<bool>(DCC_CONFIG_FILES,
        //                               "Display",
        //                               "AllowEnableMultiScaleRatio",
        //                               false));

        QDBusPendingCallWatcher *screenscaleswatcher = new QDBusPendingCallWatcher(m_displayInter->GetScreenScaleFactors(), this);
        connect(screenscaleswatcher, &QDBusPendingCallWatcher::finished, this, &DisplayWorker::onGetScreenScalesFinished);

        onMonitorsBrightnessChanged(m_displayInter->brightness());
        m_model->setBrightnessMap(m_displayInter->brightness());
        onMonitorListChanged(m_displayInter->monitors());

        m_model->setDisplayMode(m_displayInter->displayMode());
        m_model->setTouchscreenList(m_displayInter->touchscreensV2());
        m_model->setTouchMap(m_displayInter->touchMap());
        m_model->setPrimary(m_displayInter->primary());
        m_model->setScreenHeight(m_displayInter->screenHeight());
        m_model->setScreenWidth(m_displayInter->screenWidth());
        m_model->setAdjustCCTmode(m_displayInter->colorTemperatureMode());
        m_model->setColorTemperatureEnabled(m_displayInter->colorTemperatureEnabled());
        m_model->setColorTemperature(toColorTempPos(m_displayInter->colorTemperatureManual()));
        m_model->setCustomColorTempTimePeriod(m_displayInter->customColorTempTimePeriod());
        m_model->setmaxBacklightBrightness(m_displayInter->maxBacklightBrightness());
        m_model->setAutoLightAdjustIsValid(m_displayInter->hasAmbientLightSensor());

        // 初始化自动亮度
        initAutoBacklight();

        m_model->setRedshiftIsValid(m_displayInter->supportColorTemperature());
        //    m_model->setResolutionRefreshEnable(m_dccSettings->get(GSETTINGS_SHOW_MUTILSCREEN).toBool());
        //    m_model->setBrightnessEnable(m_dccSettings->get(GSETTINGS_BRIGHTNESS_ENABLE).toBool());
    }
}

void DisplayWorker::saveChanges()
{
    if (WQt::Utils::isTreeland()) {
        m_treelandBackup.clear();
    } else {
        clearBackup();
        m_displayInter->Save().waitForFinished();
        if (m_updateScale)
            setUiScale(m_currentScale);
        m_updateScale = false;
    }
}

void DisplayWorker::switchMode(const int mode, const QString &name)
{
    // 顺序：先 dissolve 旧 group，等 group_removed 与新的 OutputManager done 后再应用配置；
    // MERGE 先 enableHead/apply 成功再 createMergeGroup，EXTEND/SINGLE 等旧组移除后再 enableHead/apply。
    if (!WQt::Utils::isTreeland()) {
        m_displayInter->SwitchMode(static_cast<uchar>(mode), name).waitForFinished();
        return;
    }
    m_model->setSwitching(true);

    const QStringList groups = m_outputGroupMgr ? m_outputGroupMgr->groups().keys() : QStringList();
    if (!groups.isEmpty()) {
        m_pendingSwitch = PendingSwitch {};
        m_pendingSwitch.active = true;
        m_pendingSwitch.mode = mode;
        m_pendingSwitch.name = name;
        m_pendingSwitch.waitGroups = groups;
        m_pendingSwitch.startSerial = m_outputMgr ? m_outputMgr->serial() : 0;
        const auto currentGroups = m_outputGroupMgr->groups();
        for (auto it = currentGroups.cbegin(); it != currentGroups.cend(); ++it) {
            auto *group = it.value();
            group->dissolve();
        }
        m_transitionTimer->start();
        return;
    }
    continueSwitchMode(mode, name);
}

void DisplayWorker::continueSwitchMode(int mode, const QString &name)
{
    m_transitionTimer->stop();
    m_pendingSwitch = PendingSwitch {};
    m_pendingSwitch.active = true;
    m_pendingSwitch.applyStarted = true;
    m_pendingSwitch.awaitingDone = true;
    m_pendingSwitch.mode = mode;
    m_pendingSwitch.name = name;
    m_pendingSwitch.startSerial = m_outputMgr ? m_outputMgr->serial() : 0;
    m_model->setSwitching(true);
    m_transitionTimer->start();

    auto updateDisplayModeFromCurrentState = [this]() {
        updateOutputGroups();
        updateTreelandDisplayMode();
    };

    if (!m_outputMgr) {
        updateDisplayModeFromCurrentState();
        return;
    }

    if (mode == MERGE_MODE) {
        if (!m_outputGroupMgr) {
            updateDisplayModeFromCurrentState();
            return;
        }
        auto *opCfg = m_outputMgr->createConfiguration();
        if (!opCfg) {
            updateDisplayModeFromCurrentState();
            return;
        }
        for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
            auto *cfgHead = opCfg->enableHead(it.value());
            if (!cfgHead) {
                opCfg->deleteLater();
                updateDisplayModeFromCurrentState();
                return;
            }
            if (!it.key()->enable()) {
                WQt::OutputMode *preferMode = nullptr;
                for (auto *headMode : it.value()->property(WQt::OutputHead::Modes).value<QList<WQt::OutputMode *>>()) {
                    preferMode = headMode;
                    if (headMode->isPreferred()) {
                        break;
                    }
                }
                if (preferMode) {
                    cfgHead->setMode(preferMode);
                }
            }
        }
        connect(opCfg, &WQt::OutputConfiguration::succeeded, this, [this, mode, name, opCfg]() {
            m_pendingSwitch.applySucceeded = true;
            m_pendingSwitch.applySerial = opCfg->serial();
            if (!createMergeGroup()) {
                m_pendingMerge = true;
            }
        });
        connect(opCfg, &WQt::OutputConfiguration::succeeded, opCfg, &QObject::deleteLater);
        connect(opCfg, &WQt::OutputConfiguration::failed, this, [this, mode, name, opCfg]() {
            m_pendingSwitch.applySucceeded = true;
            m_pendingSwitch.applySerial = opCfg->serial();
            updateOutputGroups();
            updateTreelandDisplayMode();
        });
        connect(opCfg, &WQt::OutputConfiguration::canceled, this, [this, mode, name, opCfg]() {
            m_pendingSwitch.applySucceeded = true;
            m_pendingSwitch.applySerial = opCfg->serial();
            updateOutputGroups();
            updateTreelandDisplayMode();
        });
        connect(opCfg, &WQt::OutputConfiguration::failed, opCfg, &QObject::deleteLater);
        connect(opCfg, &WQt::OutputConfiguration::canceled, opCfg, &QObject::deleteLater);
        opCfg->apply();
        return;
    }

    auto *opCfg = m_outputMgr->createConfiguration();
    if (!opCfg) {
        updateDisplayModeFromCurrentState();
        return;
    }
    m_model->setDisplayMode(mode);

    for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
        switch (mode) {
        case EXTEND_MODE: {
            qCDebug(DdcDisplayWorker) << "extend mode enables" << it.key()->name();
            auto *cfgHead = opCfg->enableHead(it.value());
            if (!cfgHead) {
                opCfg->deleteLater();
                updateDisplayModeFromCurrentState();
                return;
            }
            break;
        }
        case SINGLE_MODE: {
            if (it.key()->name() == name) {
                qCDebug(DdcDisplayWorker) << "single mode enables" << name;
                auto *cfgHead = opCfg->enableHead(it.value());
                if (!cfgHead) {
                    opCfg->deleteLater();
                    updateDisplayModeFromCurrentState();
                    return;
                }
                WQt::OutputMode *preferMode = nullptr;
                for (auto *headMode : it.value()->property(WQt::OutputHead::Modes).value<QList<WQt::OutputMode *>>()) {
                    preferMode = headMode;
                    if (headMode->isPreferred()) {
                        break;
                    }
                }
                if (preferMode) {
                    cfgHead->setMode(preferMode);
                }
            } else {
                opCfg->disableHead(it.value());
            }
            break;
        }
        default:
            break;
        }
    }

    connect(opCfg, &WQt::OutputConfiguration::succeeded, opCfg, &QObject::deleteLater);
    connect(opCfg, &WQt::OutputConfiguration::failed, opCfg, &QObject::deleteLater);
    connect(opCfg, &WQt::OutputConfiguration::canceled, opCfg, &QObject::deleteLater);
    connect(opCfg, &WQt::OutputConfiguration::succeeded, this, [this, mode, name, opCfg]() {
        m_pendingSwitch.applySucceeded = true;
        m_pendingSwitch.applySerial = opCfg->serial();
        QTimer::singleShot(200, this, [this]() {
            if (m_pendingSwitch.active && transitionFinalReady()) {
                commitTransition(QStringLiteral("apply-succeeded"));
            }
        });
    });
    connect(opCfg, &WQt::OutputConfiguration::failed, this, [this, mode, name, opCfg]() {
        m_pendingSwitch.applySucceeded = true;
        m_pendingSwitch.applySerial = opCfg->serial();
    });
    connect(opCfg, &WQt::OutputConfiguration::canceled, this, [this, mode, name, opCfg]() {
        m_pendingSwitch.applySucceeded = true;
        m_pendingSwitch.applySerial = opCfg->serial();
    });
    opCfg->apply();
}

void DisplayWorker::onMonitorListChanged(const QList<QDBusObjectPath> &mons)
{
    QList<QString> ops;
    for (const auto *mon : m_monitors.keys())
        ops << mon->path();

    qCDebug(DdcDisplayWorker) << mons.size();
    QList<QString> pathList;
    for (const auto &op : mons) {
        const QString path = op.path();
        pathList << path;
        if (!ops.contains(path))
            monitorAdded(path);
    }

    for (const auto &op : ops)
        if (!pathList.contains(op))
            monitorRemoved(op);

    // 切换显示器后读取缩放配置，生效方式仍由原有 XSettings 服务处理。
    QDBusPendingCallWatcher *scalewatcher = new QDBusPendingCallWatcher(m_displayInter->GetScaleFactor(), this);
    connect(scalewatcher, &QDBusPendingCallWatcher::finished, this, &DisplayWorker::onGetScaleFinished);
}

void DisplayWorker::onWlMonitorListChanged()
{
    if (!m_outputMgr)
        return;

    // Only check new output here, listen OutputHead::finished for remove
    auto heads = m_outputMgr->heads();

    qCDebug(DdcDisplayWorker) << heads.size();
    for (auto *head : heads) {
        bool isNew = true;
        for (const auto *oldHead : m_wl_monitors.values())
            if (head == oldHead) {
                isNew = false;
                break;
            }
        if (isNew) {
            wlMonitorAdded(head);
            if (m_uuidHeadMgr && m_uuidHeadMgr->isActive())
                m_uuidHeadMgr->requestUuid(head->get());
        }
    }
    updateControl();
}

void DisplayWorker::updateWallpaper()
{
    for (auto it(m_monitors.cbegin()); it != m_monitors.cend(); ++it) {
        updateMonitorWallpaper(it.key());
    }
}

void DisplayWorker::updateMonitorWallpaper(Monitor *mon)
{
    QString wallpaper = m_displayInter->GetCurrentWorkspaceBackgroundForMonitor(mon->name());
    if (isVideoFile(wallpaper)) {
        wallpaper = resolveVideoThumbnail(wallpaper, mon);
    }
    mon->setWallpaper(wallpaper);
}

void DisplayWorker::updateWallpaperFromWayland()
{
    for (auto *screen : QGuiApplication::screens())
        ensureWallpaperContext(screen);
}

void DisplayWorker::ensureWallpaperContext(QScreen *screen)
{
    if (!screen || !m_wallpaperMgr || !m_wallpaperMgr->isActive())
        return;
    if (m_pendingSwitch.active || m_model->switching())
        return;

    auto *output = m_screen_outputs.value(screen);
    if (!output)
        return;
    if (!WQt::Utils::isOutputAlive(output))
        return;

    auto *wp = m_wallpaperMgr->getWallpaper(output);
    if (!wp)
        return;

    connect(wp, &WQt::Wallpaper::changed, this, &DisplayWorker::onWallpaperChanged, Qt::UniqueConnection);

    if (wp->sourceType() == WallpaperSourceTypeVideo && !wp->fileSource().isEmpty()) {
        for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
            if (isSameOutput(it.key(), screen)) {
                it.key()->setWallpaper(resolveVideoThumbnail(wp->fileSource(), it.key()));
                break;
            }
        }
    }
}

void DisplayWorker::onWallpaperChanged(const QString &fileSource, uint32_t sourceType, uint32_t role)
{
    Q_UNUSED(role);
    auto *wp = qobject_cast<WQt::Wallpaper *>(sender());
    if (!wp || !wp->output())
        return;

    QScreen *screen = nullptr;
    for (auto it(m_screen_outputs.cbegin()); it != m_screen_outputs.cend(); ++it) {
        if (it.value() == wp->output()) {
            screen = it.key();
            break;
        }
    }

    if (!screen)
        return;

    for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
        if (isSameOutput(it.key(), screen)) {
            QString wallpaper = fileSource;
            if (sourceType == WallpaperSourceTypeVideo) {
                wallpaper = resolveVideoThumbnail(fileSource, it.key());
            }
            it.key()->setWallpaper(wallpaper);
            break;
        }
    }
}

void DisplayWorker::updateOutputGroups()
{
    if (!m_outputGroupMgr)
        return;

    // Groups are published even while their uuids are unresolved: the names
    // are filled in by the later update triggered from onUuidChanged. With no
    // monitors tracked at all the group manager outlived the
    // output-management global, so there is nothing to fold and the model must
    // not keep a merged entry.
    if (m_wl_monitors.isEmpty()) {
        m_model->setVirtualOutput({});
        return;
    }

    const auto groups = m_outputGroupMgr->groups();
    QMap<QString, QStringList> virtualOutputMap;
    for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
        // A group maps to one merged screen: the source output plus its
        // mirrors. Keeping the source in the list is what lets the UI fold
        // the whole group into a single DccScreen (mirrors lose their
        // wl_output while copy mode is engaged and must not appear as
        // separate screens).
        QStringList monitorNames;
        const QString sourceName = uuidToMonitorName(it.value()->sourceUuid());
        if (!sourceName.isEmpty())
            monitorNames.append(sourceName);
        for (const auto &uuid : it.value()->mirrorUuids()) {
            const QString name = uuidToMonitorName(uuid);
            if (!name.isEmpty())
                monitorNames.append(name);
        }
        virtualOutputMap.insert(it.key(), monitorNames);
    }
    m_model->setVirtualOutput(virtualOutputMap);
}

bool DisplayWorker::createMergeGroup()
{
    if (!m_outputGroupMgr || !m_uuidHeadMgr) {
        return false;
    }

    // Resolve source uuid (primary monitor) and mirror uuids. Every output
    // must have a uuid: sending an empty uuid would be rejected (or worse,
    // resolve to the wrong output), so bail out and retry from uuidChanged.
    QString sourceUuid;
    QStringList mirrorUuids;
    for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
        const QString uuid = m_uuidHeadMgr->uuidForHead(it.value()->get());
        if (uuid.isEmpty()) {
            qCDebug(DdcDisplayWorker) << "Cannot create merge group: uuid not resolved for"
                                      << it.key()->name();
            return false;
        }
        if (it.key()->name() == m_model->primary()) {
            sourceUuid = uuid;
        } else {
            mirrorUuids.append(uuid);
        }
    }

    if (sourceUuid.isEmpty()) {
        qCWarning(DdcDisplayWorker) << "Cannot create merge group: source uuid not resolved";
        return false;
    }

    auto *group = m_outputGroupMgr->createGroup(sourceUuid);
    if (!group)
        return false;

    // After initial state is received, add mirror outputs and commit.
    connect(group, &WQt::OutputGroup::initialStateDone, this, [group, mirrorUuids]() {
        for (const auto &uuid : mirrorUuids)
            group->addOutput(uuid);
        group->commit();
    });

    m_model->setDisplayMode(MERGE_MODE);
    return true;
}

void DisplayWorker::updateTreelandDisplayMode()
{
    if (m_outputGroupMgr) {
        // Copy mode is engaged whenever a group folds at least two outputs: a
        // source plus one or more mirrors. The group must still have a live
        // source, otherwise the screens behind it are gone and the UI would
        // stay in merge mode with nothing to merge (e.g. the group manager
        // outliving the output-management global). Mirrors are counted from
        // the group state rather than resolved back to monitors: in copy mode
        // the compositor may stop exposing the mirrored outputs.
        const auto groups = m_outputGroupMgr->groups();
        for (auto *group : groups) {
            const int screenCount = group->mirrorUuids().size()
                + (group->sourceUuid().isEmpty() ? 0 : 1);
            if (screenCount >= 2 && !uuidToMonitorName(group->sourceUuid()).isEmpty()) {
                m_model->setDisplayMode(MERGE_MODE);
                return;
            }
        }
    }

    int enabledCount = 0;
    for (auto *monitor : m_model->monitorList()) {
        if (monitor->enable())
            ++enabledCount;
    }

    m_model->setDisplayMode(enabledCount == 1 && m_model->monitorList().size() > 1 ? SINGLE_MODE : EXTEND_MODE);
}

void DisplayWorker::onBrightnessChanged(WQt::ColorControl *colorControl, double brightness)
{
    brightness = qBound(0.0, brightness / 100.0, 1.0);
    for (auto it(m_control_monitors.cbegin()); it != m_control_monitors.cend(); ++it) {
        if (it.value().control == colorControl) {
            it.key()->setBrightness(brightness);
            return;
        }
    }
}

void DisplayWorker::onMonitorsBrightnessChanged(const BrightnessMap &brightness)
{
    if (brightness.isEmpty())
        return;

    for (auto it = m_monitors.begin(); it != m_monitors.end(); ++it) {
        it.key()->setBrightness(brightness[it.key()->name()]);
    }
}

void DisplayWorker::onGetScaleFinished(QDBusPendingCallWatcher *w)
{
    QDBusPendingReply<double> reply = w->reply();

    m_model->setUIScale(reply);

    w->deleteLater();
}

void DisplayWorker::onGetScreenScalesFinished(QDBusPendingCallWatcher *w)
{
    QDBusPendingReply<QMap<QString, double>> reply = w->reply();
    QMap<QString, double> rmap = reply;

    for (auto &m : m_model->monitorList()) {
        if (rmap.find(m->name()) != rmap.end()) {
            m->setScale(rmap.value(m->name()) < 1.0 ? m_model->uiScale() : rmap.value(m->name()));
        }
    }

    w->deleteLater();
}

void DisplayWorker::onOutputManagerActive()
{
    if (!m_outputMgr || !m_outputMgr->isActive()) {
        // The wlr-output-management global just went inactive (compositor
        // crash / restart). OutputManager has already destroyed its own heads
        // without emitting finished, so the m_wl_monitors values are dangling
        // pointers. Drop our per-monitor state too: a reconnect rebuilds the
        // list from scratch instead of duplicating the stale screens.
        qCCritical(DdcDisplayWorker) << "Unable to start the output manager, clearing stale monitors";
        clearAllMonitors();
        return;
    }

    m_model->setResolutionRefreshEnable(true);
    m_model->setBrightnessEnable(false);

    m_model->setColorTemperatureEnabled(true);
    m_model->setAdjustCCTmode(0);
    m_model->setColorTemperature(toColorTempPos(m_defaultMode));
    m_model->setRedshiftIsValid(true);

    connect(m_outputMgr, &WQt::OutputManager::done, this, &DisplayWorker::onWlOutputManagerDone, Qt::UniqueConnection);
}

void DisplayWorker::onTreeLandOutputManagerActive()
{
    if (!m_treelandOutputMgr || !m_treelandOutputMgr->isActive()) {
        qCCritical(DdcDisplayWorker) << "Unable to start the treeland output manager";
        return;
    }

    updateControl();
}

void DisplayWorker::onOutputGroupManagerActive()
{
    if (!m_outputGroupMgr || !m_outputGroupMgr->isActive()) {
        qCCritical(DdcDisplayWorker) << "Unable to start the output group manager";
        return;
    }

    // The signal plumbing lives in initTreeland(): binding it here would stack
    // a new lambda on every compositor reconnect (lambdas cannot be unique
    // connections) and rebuild the mirror groups several times per batch.
    if (m_outputGroupMgr->groups().isEmpty()) {
        updateOutputGroups();
    }
    updateTreelandDisplayMode();
}

void DisplayWorker::onGroupAdded(const QString &name)
{
    Q_UNUSED(name)
    onOutputGroupsChanged();
}

void DisplayWorker::onGroupRemoved(const QString &name)
{
    if (m_pendingSwitch.active) {
        m_pendingSwitch.waitGroups.removeAll(name);
        if (m_pendingSwitch.waitGroups.isEmpty()) {
            m_pendingSwitch.awaitingDone = true;
            if (!m_pendingSwitch.applyStarted) {
                const int mode = m_pendingSwitch.mode;
                const QString name = m_pendingSwitch.name;
                QTimer::singleShot(0, this, [this, mode, name]() {
                    if (m_pendingSwitch.active && !m_pendingSwitch.applyStarted
                        && m_pendingSwitch.waitGroups.isEmpty()) {
                        continueSwitchMode(mode, name);
                    }
                });
            }
        }
    }
    // The group is already gone from the manager here, so the signature
    // comparison sees the new layout. A removal that is not followed by a
    // state/done event still has to discard the controls of the old layout.
    onOutputGroupsChanged();
}

void DisplayWorker::onOutputGroupsChanged()
{
    if (m_pendingSwitch.active && m_pendingSwitch.mode == MERGE_MODE && m_outputGroupMgr) {
        const auto groups = m_outputGroupMgr->groups();
        for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
            if (!it.value()->mirrorUuids().isEmpty() && !it.value()->sourceUuid().isEmpty()) {
                m_pendingSwitch.groupReady = true;
                break;
            }
        }
    }
    // groupsDone carries no payload and groupStateChanged's arguments are
    // already folded into OutputGroupManager's own state, so both refresh the
    // model the same way.
    updateOutputGroups();
    updateTreelandDisplayMode();

    rebuildControlsForGroupLayout();

    if (m_pendingSwitch.active && m_pendingSwitch.mode == MERGE_MODE
        && m_pendingSwitch.applySucceeded && m_pendingSwitch.groupReady) {
        commitTransition(QStringLiteral("group-ready"));
    }
}

bool DisplayWorker::rebuildControlsForGroupLayout()
{
    // Entering or leaving copy mode changes which outputs are live: the
    // picture control of an output that becomes a mirror is reported as
    // invalid_output and stays inert. Rebuild the controls against the new
    // output state so brightness keeps working after a mode switch. Only a
    // real layout change does this, so a repeated event for the same groups
    // cannot churn the objects.
    QStringList signature;
    if (m_outputGroupMgr) {
        const auto groups = m_outputGroupMgr->groups();
        for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
            QStringList entry { it.key(), it.value()->sourceUuid() };
            entry += it.value()->mirrorUuids();
            signature << entry.join(QLatin1Char('|'));
        }
    }
    signature.sort();
    if (signature == m_outputGroupSignature)
        return false;
    m_outputGroupSignature = signature;

    const auto controls = m_control_monitors;
    m_control_monitors.clear();
    for (auto it(controls.cbegin()); it != controls.cend(); ++it) {
        if (it.value().control)
            it.value().control->deleteLater();
    }
    // The monitors survive the rebuild, so the brightness they requested
    // while no control was usable is kept: the recreated control replays it
    // as soon as the compositor reports the output as live.
    updateControl();
    return true;
}

void DisplayWorker::onUuidHeadMgrActive()
{
    if (!m_uuidHeadMgr || !m_uuidHeadMgr->isActive())
        return;

    // Retry uuid requests for all known heads now that the extension is active.
    // This may run before the output manager delivered its heads, in which case
    // the list is empty and the later head events must request the uuids.
    if (!m_outputMgr)
        return;
    const auto heads = m_outputMgr->heads();
    for (auto *head : heads)
        m_uuidHeadMgr->requestUuid(head->get());
}

void DisplayWorker::onWallpaperManagerActive()
{
    if (!m_wallpaperMgr || !m_wallpaperMgr->isActive()) {
        qCCritical(DdcDisplayWorker) << "Unable to start the wallpaper manager";
        return;
    }

    updateWallpaperFromWayland();
}

void DisplayWorker::onWlOutputManagerDone()
{
    const uint32_t serial = m_outputMgr ? m_outputMgr->serial() : 0;
    onWlMonitorListChanged();

    updateTreelandDisplayMode();
    updatePrimaryOutput();

    if (m_pendingSwitch.active && m_pendingSwitch.applySucceeded) {
        if (transitionFinalReady()) {
            commitTransition(QStringLiteral("final-done"));
            return;
        }
    }
    if (m_pendingSwitch.active && m_pendingSwitch.awaitingDone
        && !m_pendingSwitch.applyStarted
        && serial != m_pendingSwitch.startSerial) {
        const int mode = m_pendingSwitch.mode;
        const QString name = m_pendingSwitch.name;
        continueSwitchMode(mode, name);
    }
}

bool DisplayWorker::transitionFinalReady() const
{
    if (!m_pendingSwitch.active || !m_pendingSwitch.applySucceeded)
        return false;
    if (!m_outputMgr)
        return false;
    const auto heads = m_outputMgr->heads();
    auto headEnabled = [&](const QString &name, bool *found) {
        *found = false;
        for (auto *head : heads) {
            if (head->name() == name) {
                *found = true;
                return head->property(WQt::OutputHead::Enabled).toBool();
            }
        }
        return false;
    };
    const uint32_t serial = m_outputMgr->serial();
    if (m_pendingSwitch.mode == MERGE_MODE) {
        if (!m_pendingSwitch.groupReady || serial == m_pendingSwitch.applySerial || heads.isEmpty())
            return false;
        const auto groups = m_outputGroupMgr ? m_outputGroupMgr->groups() : QMap<QString, WQt::OutputGroup *>();
        for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
            if (!it.value()->mirrorUuids().isEmpty() && !it.value()->sourceUuid().isEmpty())
                return true;
        }
        return false;
    }
    if (m_pendingSwitch.mode == SINGLE_MODE) {
        bool found = false;
        const bool targetEnabled = headEnabled(m_pendingSwitch.name, &found);
        if (!found || !targetEnabled)
            return false;
        for (auto *head : heads) {
            if (head->name() != m_pendingSwitch.name
                && head->property(WQt::OutputHead::Enabled).toBool())
                return false;
        }
        for (auto *monitor : m_model->monitorList()) {
            if (monitor->name() == m_pendingSwitch.name) {
                if (!monitor->enable())
                    return false;
            } else if (monitor->enable()) {
                return false;
            }
        }
        return true;
    }
    if (m_pendingSwitch.mode == EXTEND_MODE) {
        const auto monitors = m_model->monitorList();
        if (monitors.size() < 2)
            return false;
        for (auto *monitor : monitors) {
            bool found = false;
            if (!headEnabled(monitor->name(), &found) || !found || !monitor->enable())
                return false;
        }
        for (auto *head : heads) {
            if (!head->property(WQt::OutputHead::Enabled).toBool())
                return false;
        }
        return true;
    }
    return false;
}

void DisplayWorker::commitTransition(const QString &reason)
{
    Q_UNUSED(reason);
    m_transitionTimer->stop();
    m_pendingSwitch = PendingSwitch {};
    m_model->setSwitching(false);
    QTimer::singleShot(3000, this, [this]() {
        if (m_pendingSwitch.active || m_model->switching())
            return;
        for (auto *screen : QGuiApplication::screens())
            ensureWallpaperContext(screen);
    });
}

void DisplayWorker::updatePrimaryOutput()
{
    if (m_treelandOutputMgr)
        m_model->setPrimary(uuidToMonitorName(m_treelandOutputMgr->mPrimaryOutput));
}

uint32_t DisplayWorker::toColorTemp(int pos)
{
    int kelvin = pos > 50 ? (m_defaultMode - (m_defaultMode - m_tcMinValue) * (pos - 50) * 0.02) : (m_defaultMode + (m_tcMaxValue - m_defaultMode) * (50 - pos) * 0.02);
    if (kelvin < 1000)
        kelvin = 1000;
    else if (kelvin > 20000)
        kelvin = 20000;
    return static_cast<uint32_t>(kelvin);
}

int DisplayWorker::toColorTempPos(uint32_t temperature)
{
    int kelvin = static_cast<int>(temperature);
    if ((m_tcMaxValue <= m_defaultMode && kelvin >= m_defaultMode ) || (m_defaultMode <= m_tcMinValue && kelvin <= m_defaultMode)) {
        qCWarning(DdcDisplayWorker) << "Invalid color temperature range, returning mid-point";
        return 50;
    }
    int pos = kelvin >= m_defaultMode ? (m_tcMaxValue - kelvin) * 50.0 / (m_tcMaxValue - m_defaultMode) : 50 + (m_defaultMode - kelvin) * 50.0 / (m_defaultMode - m_tcMinValue);
    if (pos < 0) {
        pos = 0;
    } else if (pos > 100) {
        pos = 100;
    }
    return pos;
}
void DisplayWorker::initCTMData()
{
    QFile file(EyeProtectionConfig);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qCWarning(DdcDisplayWorker) << "Config file is not exist: " << EyeProtectionConfig;
        return;
    }
    QXmlStreamReader xml(&file);
    QVector<int> val;
    while (!xml.atEnd() && !xml.hasError()) {
        QXmlStreamReader::TokenType token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            // 获取PanelCCT和RgbGammaLut的值
            if (xml.name() == "param") {
                QString paramName = xml.attributes().value("name").toString();
                QString paramValue = xml.readElementText();
                if (paramName == "PanelCCT") {
                    val.push_back(paramValue.toInt());
                }
            }
        }
    }
    // 关闭文件
    file.close();
    if (val.isEmpty()) {
        qCWarning(DdcDisplayWorker) << "No PanelCCT param found in config:" << EyeProtectionConfig;
        return;
    }
    std::sort(val.begin(), val.end());
    m_tcMinValue = val.first();
    m_tcMaxValue = val.last();
    m_defaultMode = 4500;
}
#ifndef DCC_DISABLE_ROTATE

constexpr static int wlRotate2dcc(int wlRotate)
{
    switch (wlRotate) {
    case WL_OUTPUT_TRANSFORM_NORMAL:
        return Monitor::RotationNormal;
    case WL_OUTPUT_TRANSFORM_90:
        return Monitor::Rotation90;
    case WL_OUTPUT_TRANSFORM_180:
        return Monitor::Rotation180;
    case WL_OUTPUT_TRANSFORM_270:
        return Monitor::Rotation270;
    default:
        qWarning("dcc dont support FLIPPED");
        return 0;
    }
}

constexpr static int dccRotate2wl(int dccRotate)
{
    switch (dccRotate) {
    case Monitor::RotationNormal:
        return WL_OUTPUT_TRANSFORM_NORMAL;
    case Monitor::Rotation90:
        return WL_OUTPUT_TRANSFORM_90;
    case Monitor::Rotation180:
        return WL_OUTPUT_TRANSFORM_180;
    case Monitor::Rotation270:
        return WL_OUTPUT_TRANSFORM_270;
    default:
        qWarning("unkone dccRotate, feedback to normal");
        return WL_OUTPUT_TRANSFORM_NORMAL;
    }
}

void DisplayWorker::setMonitorRotate(Monitor *mon, const quint16 rotate)
{
    if (m_pendingSwitch.active) {
        return;
    }
    m_model->setmodeChanging(true);
    if (WQt::Utils::isTreeland()) {
        auto *opCfg = m_outputMgr ? m_outputMgr->createConfiguration() : nullptr;
        if (!opCfg)
            return;

        for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
            if (!it.key()->enable()) {
                opCfg->disableHead(it.value());
                continue;
            }
            auto *cfgHead = opCfg->enableHead(it.value());
            if (it.key() == mon) {
                cfgHead->setTransform(dccRotate2wl(rotate));
            }
        }
        opCfg->apply();
    } else {
        if (m_model->displayMode() == MERGE_MODE) {
            for (auto *m : m_monitors) {
                m->SetRotation(rotate).waitForFinished();
            }
        } else {
            MonitorDBusProxy *inter = m_monitors.value(mon);
            inter->SetRotation(rotate).waitForFinished();
        }
    }
}
#endif

void DisplayWorker::setPrimary(const QString &name)
{
    if (m_pendingSwitch.active) {
        return;
    }
    if (WQt::Utils::isTreeland()) {
        if (m_treelandOutputMgr) {
            // Resolve the monitor name to an OutputHead, then to a uuid.
            struct zwlr_output_head_v1 *head = nullptr;
            for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
                if (it.key()->name() == name) {
                    head = it.value()->get();
                    break;
                }
            }
            if (!head) {
                qCWarning(DdcDisplayWorker) << "cannot set primary output: no head found for" << name;
                return;
            }
            QString uuid = m_uuidHeadMgr ? m_uuidHeadMgr->uuidForHead(head) : QString();
            if (uuid.isEmpty()) {
                // uuid not yet received; defer until uuidChanged fires.
                m_pendingPrimaryName = name;
                qCWarning(DdcDisplayWorker) << "deferring set primary output: uuid not ready for" << name;
                return;
            }
            m_pendingPrimaryName.clear();
            m_treelandOutputMgr->setPrimaryOutput(uuid);
        }
    } else {
        m_displayInter->SetPrimary(name);
    }
}

void DisplayWorker::setMonitorEnable(Monitor *monitor, const bool enable)
{
    if (m_pendingSwitch.active) {
        return;
    }
    if (WQt::Utils::isTreeland()) {
        auto *opCfg = m_outputMgr ? m_outputMgr->createConfiguration() : nullptr;
        if (!opCfg)
            return;

        for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
            if (it.key() == monitor) {
                if (enable) {
                    auto *cfgHead = opCfg->enableHead(it.value());
                    WQt::OutputMode *preferMode = nullptr;
                    for (auto *mode : it.value()->property(WQt::OutputHead::Modes).value<QList<WQt::OutputMode *>>()) {
                        preferMode = mode;
                        if (mode->isPreferred())
                            break;
                    }
                    cfgHead->setMode(preferMode);
                } else {
                    opCfg->disableHead(it.value());
                }
            } else {
                if (!it.key()->enable()) {
                    opCfg->disableHead(it.value());
                } else {
                    opCfg->enableHead(it.value());
                }
            }
        }
        opCfg->apply();
    } else {
        MonitorDBusProxy *inter = m_monitors.value(monitor);
        inter->Enable(enable).waitForFinished();
        applyChanges();
    }
}

void DisplayWorker::applyChanges()
{
    if (m_pendingSwitch.active) {
        return;
    }
    if (WQt::Utils::isTreeland()) {
        // Treeland applies configurations immediately through
        // wlr-output-management; the delayed ApplyChanges/Save cycle used by
        // the X11 daemon is not applicable here.
        return;
    }
    if (!m_timer->isActive()) {
        m_timer->start();
    }
}

void DisplayWorker::setColorTemperatureEnabled(bool enabled)
{
    if (WQt::Utils::isTreeland()) {
        const uint32_t temp = enabled ? toColorTemp(m_model->colorTemperature()) : toColorTemp(m_defaultMode);
        applyColorTemperature(temp);
    } else {
        m_displayInter->setColorTemperatureEnabled(enabled);
    }
}

void DisplayWorker::setColorTemperature(int pos)
{
    if (WQt::Utils::isTreeland()) {
        applyColorTemperature(toColorTemp(pos));
    } else {
        m_displayInter->SetColorTemperature(toColorTemp(pos)).waitForFinished();
    }
}

void DisplayWorker::applyColorTemperature(uint temp)
{
    // Monitors without a ready control are remembered for replay.
    for (auto *monitor : m_wl_monitors.keys()) {
        const auto ctxIt = m_control_monitors.constFind(monitor);
        if (ctxIt != m_control_monitors.cend() && ctxIt.value().control && ctxIt.value().ready) {
            ctxIt.value().control->setColorTemperature(temp);
            m_pendingColorTemperature.remove(monitor);
        } else {
            m_pendingColorTemperature.insert(monitor, temp);
        }
    }
}

void DisplayWorker::SetMethodAdjustCCT(int mode)
{
    if (WQt::Utils::isTreeland()) {
        qCDebug(DdcDisplayWorker) << "==treeland==" << "SetMethodAdjustCCT:" << mode;
    } else {
        m_displayInter->SetMethodAdjustCCT(mode);
    }
}

void DisplayWorker::setCustomColorTempTimePeriod(const QString &timePeriod)
{
    m_displayInter->SetCustomColorTempTimePeriod(timePeriod);
}

void DisplayWorker::setCurrentFillMode(Monitor *mon, const QString fillMode)
{
    if (WQt::Utils::isTreeland()) {
        // TODO: support treeland
    } else {
        MonitorDBusProxy *inter = m_monitors.value(mon);
        Q_ASSERT(inter);
        inter->setCurrentFillMode(fillMode);
    }
}

void DisplayWorker::backupConfig()
{
    if (WQt::Utils::isTreeland()) {
        m_treelandBackup.clear();
        for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
            Monitor *mon = it.key();
            WQt::OutputHead *head = it.value();
            TreelandBackupState state;
            state.enabled = head->property(WQt::OutputHead::Enabled).toBool();
            auto *mode = head->property(WQt::OutputHead::CurrentMode).value<WQt::OutputMode *>();
            if (mode) {
                state.modeWidth = mode->size().width();
                state.modeHeight = mode->size().height();
                state.modeRefresh = mode->refreshRate();
            } else {
                // CurrentMode may be transiently unavailable while the
                // compositor is updating the head; fall back to the state
                // cached by the Monitor model.
                const Resolution current = mon->currentMode();
                state.modeWidth = current.width();
                state.modeHeight = current.height();
                state.modeRefresh = qRound(current.rate() * 1000.0);
            }
            state.position = head->property(WQt::OutputHead::Position).toPoint();
            state.scale = head->property(WQt::OutputHead::Scale).toDouble();
            state.transform = head->property(WQt::OutputHead::Transform).toInt();
            m_treelandBackup.insert(head, state);
            qCDebug(DdcDisplayWorker) << "backupConfig treeland: head" << mon->name()
                                      << "enabled" << state.enabled
                                      << "mode" << state.modeWidth << "x" << state.modeHeight
                                      << "@" << state.modeRefresh << "mHz"
                                      << "currentMode" << mode
                                      << "position" << state.position
                                      << "scale" << state.scale
                                      << "transform" << state.transform;
        }
        qCDebug(DdcDisplayWorker) << "backupConfig treeland: saved" << m_treelandBackup.size() << "heads";
    } else {
        m_displayConfig = m_displayInter->GetConfig();
    }
}

void DisplayWorker::clearBackup()
{
    m_displayConfig.clear();
}

void DisplayWorker::resetBackup()
{
    if (WQt::Utils::isTreeland()) {
        qCDebug(DdcDisplayWorker) << "resetBackup treeland: backup heads" << m_treelandBackup.size();
        if (m_treelandBackup.isEmpty()) {
            qCWarning(DdcDisplayWorker) << "resetBackup treeland: no backup state to restore";
            return;
        }

        auto *opCfg = m_outputMgr ? m_outputMgr->createConfiguration() : nullptr;
        if (!opCfg) {
            qCWarning(DdcDisplayWorker) << "resetBackup treeland: failed to create configuration";
            return;
        }

        for (auto it(m_treelandBackup.cbegin()); it != m_treelandBackup.cend(); ++it) {
            WQt::OutputHead *head = it.key();
            const TreelandBackupState &state = it.value();
            if (!m_wl_monitors.values().contains(head)) {
                qCWarning(DdcDisplayWorker) << "resetBackup treeland: skip removed head" << head;
                continue;
            }
            const QString headName = head->property(WQt::OutputHead::Name).toString();
            qCDebug(DdcDisplayWorker) << "resetBackup treeland: restoring head" << head
                                      << headName << "enabled" << state.enabled
                                      << "mode" << state.modeWidth << "x" << state.modeHeight
                                      << "@" << state.modeRefresh << "mHz";
            if (!state.enabled) {
                opCfg->disableHead(head);
                continue;
            }
            auto *cfgHead = opCfg->enableHead(head);
            if (!cfgHead) {
                qCWarning(DdcDisplayWorker) << "resetBackup treeland: failed to enable head" << headName;
                continue;
            }

            if (state.modeWidth > 0 && state.modeHeight > 0) {
                WQt::OutputMode *mode = nullptr;
                for (auto *candidate : head->property(WQt::OutputHead::Modes).value<QList<WQt::OutputMode *>>()) {
                    if (candidate->size().width() != state.modeWidth || candidate->size().height() != state.modeHeight)
                        continue;
                    if (state.modeRefresh > 0 && qAbs(candidate->refreshRate() - state.modeRefresh) > 1)
                        continue;
                    mode = candidate;
                    break;
                }
                if (mode) {
                    qCDebug(DdcDisplayWorker) << "resetBackup treeland: setMode" << mode
                                              << mode->size() << mode->refreshRate();
                    cfgHead->setMode(mode);
                } else {
                    // The old mode object may have disappeared or been
                    // updated in place; restore the mode by its spec.
                    qCDebug(DdcDisplayWorker) << "resetBackup treeland: no matching mode, setCustomMode"
                                              << state.modeWidth << state.modeHeight << state.modeRefresh;
                    cfgHead->setCustomMode(QSize(state.modeWidth, state.modeHeight), state.modeRefresh);
                }
            } else {
                qCWarning(DdcDisplayWorker) << "resetBackup treeland: backup has no mode for head" << headName;
            }
            cfgHead->setPosition(state.position);
            cfgHead->setScale(state.scale);
            cfgHead->setTransform(state.transform);
        }
        connect(opCfg, &WQt::OutputConfiguration::succeeded, opCfg, [opCfg]() {
            qCDebug(DdcDisplayWorker) << "resetBackup treeland: configuration succeeded";
            opCfg->deleteLater();
        });
        connect(opCfg, &WQt::OutputConfiguration::failed, opCfg, [opCfg]() {
            qCWarning(DdcDisplayWorker) << "resetBackup treeland: configuration failed";
            opCfg->deleteLater();
        });
        connect(opCfg, &WQt::OutputConfiguration::canceled, opCfg, [opCfg]() {
            qCWarning(DdcDisplayWorker) << "resetBackup treeland: configuration canceled";
            opCfg->deleteLater();
        });
        qCDebug(DdcDisplayWorker) << "resetBackup treeland: applying configuration";
        opCfg->apply();
        m_treelandBackup.clear();
    } else {
        if (!m_displayConfig.isEmpty()) {

            QJsonDocument doc = QJsonDocument::fromJson(m_displayConfig.toLatin1());
            QJsonObject jsonObj = doc.object();

            QDateTime time = QDateTime::currentDateTime();
            int offset = time.offsetFromUtc() / 60;
            bool negative = offset < 0;
            if (negative)
                offset = -offset;

            jsonObj.insert("UpdateAt", QString("%1%2%3:%4").arg(time.toString("yyyy-MM-ddThh:mm:ss.zzz000000")).arg(negative ? '-' : '+').arg(offset / 60, 2, 10, QChar('0')).arg(offset % 60, 2, 10, QChar('0')));
            doc.setObject(jsonObj);

            m_displayInter->SetConfig(doc.toJson(QJsonDocument::Compact));
            clearBackup();
        }
    }
}

void DisplayWorker::setMonitorResolution(Monitor *mon, const int mode)
{
    if (m_pendingSwitch.active) {
        return;
    }
    m_model->setmodeChanging(true);
    if (WQt::Utils::isTreeland()) {
        auto *opCfg = m_outputMgr ? m_outputMgr->createConfiguration() : nullptr;
        if (!opCfg) {
            qCWarning(DdcDisplayWorker) << "setMonitorResolution: failed to create configuration";
            return;
        }

        auto res = mon->getResolutionById(mode);
        if (!res.has_value()) {
            qCWarning(DdcDisplayWorker) << "setMonitorResolution: invalid mode id" << mode;
            opCfg->deleteLater();
            return;
        }

        for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
            if (!it.key()->enable()) {
                opCfg->disableHead(it.value());
                continue;
            }
            auto *cfgHead = opCfg->enableHead(it.value());
            if (it.key() == mon) {
                bool modeSet = false;
                for (auto *mode : it.value()->property(WQt::OutputHead::Modes).value<QList<WQt::OutputMode *>>()) {
                    if (mode->size().width() == res.value().width() && mode->size().height() == res.value().height() && qFuzzyCompare(mode->refreshRate() * 0.001, res.value().rate())) {
                        qCDebug(DdcDisplayWorker) << "setMonitorResolution: setMode" << mode << mode->size() << mode->refreshRate();
                        cfgHead->setMode(mode);
                        modeSet = true;
                        break;
                    }
                }
                if (!modeSet) {
                    qCWarning(DdcDisplayWorker) << "setMonitorResolution: no matching mode for"
                                                << res.value().width() << "x" << res.value().height()
                                                << "@" << res.value().rate() << "on" << it.key()->name();
                }
            }
        }
        connect(opCfg, &WQt::OutputConfiguration::succeeded, opCfg, [opCfg]() {
            qCDebug(DdcDisplayWorker) << "setMonitorResolution: configuration succeeded";
            opCfg->deleteLater();
        });
        connect(opCfg, &WQt::OutputConfiguration::failed, opCfg, [opCfg]() {
            qCWarning(DdcDisplayWorker) << "setMonitorResolution: configuration failed";
            opCfg->deleteLater();
        });
        connect(opCfg, &WQt::OutputConfiguration::canceled, opCfg, [opCfg]() {
            qCWarning(DdcDisplayWorker) << "setMonitorResolution: configuration canceled";
            opCfg->deleteLater();
        });
        opCfg->apply();
    } else {
        MonitorDBusProxy *inter = m_monitors.value(mon);
        if (inter)
            inter->SetMode(static_cast<uint>(mode)).waitForFinished();
    }
}

void DisplayWorker::setMonitorBrightness(Monitor *mon, const double brightness)
{
    if (!mon || !qIsFinite(brightness))
        return;
    const double boundedBrightness = qBound(m_model->minimumBrightnessScale(), brightness, 1.0);
    if (WQt::Utils::isTreeland()) {
#if GAMMA_SUPPORT
        auto *gammaEffect = m_wl_gammaEffects->value(mon);
        auto *gammaConfig = m_wl_gammaConfig->value(mon);
        gammaConfig->brightness = boundedBrightness;
        gammaEffect->setConfiguration(*gammaConfig);
#else
        const auto ctxIt = m_control_monitors.constFind(mon);
        if (ctxIt == m_control_monitors.cend() || !ctxIt.value().control || !ctxIt.value().ready) {
            // No usable control right now (uuid not resolved yet, creation
            // failed, or the compositor has not confirmed the output is live).
            // Keep the request: it is replayed once the control reports ready.
            // Committing on an object that never reported a live value would
            // make the compositor assert: it has no server-side resource.
            m_pendingBrightness.insert(mon, boundedBrightness);
            return;
        }
        m_pendingBrightness.remove(mon);
        ctxIt.value().control->setBrightness(boundedBrightness * 100.0);
#endif
    } else {
        m_displayInter->SetAndSaveBrightness(mon->name(), boundedBrightness).waitForFinished();
    }
}

void DisplayWorker::updateMonitorPosition(const QHash<Monitor *, QPair<int, int>> &monitorPosition)
{
    for (auto it(monitorPosition.cbegin()); it != monitorPosition.cend(); ++it) {
        it.key()->setX(it.value().first);
        it.key()->setY(it.value().second);
    }
}

void DisplayWorker::setMonitorPosition(const QHash<Monitor *, QPair<int, int>> monitorPosition)
{
    if (m_pendingSwitch.active) {
        return;
    }
    if (WQt::Utils::isTreeland()) {
        auto *opCfg = m_outputMgr ? m_outputMgr->createConfiguration() : nullptr;
        if (!opCfg) {
            return;
        }
        for (auto it(monitorPosition.cbegin()); it != monitorPosition.cend(); ++it) {
            auto *head = m_wl_monitors.value(it.key());
            Q_ASSERT(head);
            if (!it.key()->enable()) {
                opCfg->disableHead(head);
                continue;
            }
            auto *cfgHead = opCfg->enableHead(head);
            cfgHead->setPosition({ it.value().first, it.value().second });
        }
        connect(opCfg, &WQt::OutputConfiguration::succeeded, opCfg, &QObject::deleteLater);
        connect(opCfg, &WQt::OutputConfiguration::failed, opCfg, &QObject::deleteLater);
        connect(opCfg, &WQt::OutputConfiguration::canceled, opCfg, &QObject::deleteLater);
        opCfg->apply();
    } else {
        for (auto it(monitorPosition.cbegin()); it != monitorPosition.cend(); ++it) {
            MonitorDBusProxy *inter = m_monitors.value(it.key());
            Q_ASSERT(inter);
            inter->SetPosition(static_cast<short>(it.value().first), static_cast<short>(it.value().second)).waitForFinished();
        }
        applyChanges();
    }
}

void DisplayWorker::setUiScale(const double value)
{
    qCDebug(DdcDisplayWorker) << "set display scale:" << value;
    double rv = value;
    if (rv < 0)
        rv = m_model->uiScale();

    if (WQt::Utils::isTreeland()) {
        auto *opCfg = m_outputMgr ? m_outputMgr->createConfiguration() : nullptr;
        if (!opCfg) {
            return;
        }
        for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
            if (!it.key()->enable()) {
                opCfg->disableHead(it.value());
                continue;
            }
            auto *cfgHead = opCfg->enableHead(it.value());
            cfgHead->setScale(rv);
        }
        connect(opCfg, &WQt::OutputConfiguration::succeeded, this, [this, rv]() {
            m_model->setUIScale(rv);
        });
        connect(opCfg, &WQt::OutputConfiguration::succeeded, opCfg, &QObject::deleteLater);
        connect(opCfg, &WQt::OutputConfiguration::failed, opCfg, &QObject::deleteLater);
        connect(opCfg, &WQt::OutputConfiguration::canceled, opCfg, &QObject::deleteLater);
        opCfg->apply();
    } else {
        for (auto &mm : m_model->monitorList()) {
            mm->setScale(-1);
        }
        QDBusPendingCall call = m_displayInter->SetScaleFactor(rv);

        QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
        watcher->waitForFinished();
        if (!watcher->isError()) {
            m_model->setUIScale(rv);
        }
        watcher->deleteLater();
    }
}

void DisplayWorker::setIndividualScaling(Monitor *m, const double scaling)
{
    if (!m || scaling < 1.0) {
        return;
    }

    if (WQt::Utils::isTreeland()) {
        auto *opCfg = m_outputMgr ? m_outputMgr->createConfiguration() : nullptr;
        if (!opCfg) {
            return;
        }
        for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
            if (!it.key()->enable()) {
                opCfg->disableHead(it.value());
                continue;
            }
            auto *cfgHead = opCfg->enableHead(it.value());
            if (it.key() == m) {
                cfgHead->setScale(scaling);
            }
        }
        connect(opCfg, &WQt::OutputConfiguration::succeeded, opCfg, &QObject::deleteLater);
        connect(opCfg, &WQt::OutputConfiguration::failed, opCfg, &QObject::deleteLater);
        connect(opCfg, &WQt::OutputConfiguration::canceled, opCfg, &QObject::deleteLater);
        opCfg->apply();
    } else {
        m->setScale(scaling);
        QMap<QString, double> scalemap;
        for (Monitor *m : m_model->monitorList()) {
            scalemap[m->name()] = m_model->monitorScale(m);
        }
        m_displayInter->SetScreenScaleFactors(scalemap);
    }
}

void DisplayWorker::monitorAdded(const QString &path)
{
    MonitorDBusProxy *inter = new MonitorDBusProxy(path, this);
    Monitor *mon = new Monitor(this);

    connect(inter, &MonitorDBusProxy::XChanged, mon, &Monitor::setX);
    connect(inter, &MonitorDBusProxy::YChanged, mon, &Monitor::setY);
    connect(inter, &MonitorDBusProxy::WidthChanged, mon, &Monitor::setW);
    connect(inter, &MonitorDBusProxy::HeightChanged, mon, &Monitor::setH);
    connect(inter, &MonitorDBusProxy::MmWidthChanged, mon, &Monitor::setMmWidth);
    connect(inter, &MonitorDBusProxy::MmHeightChanged, mon, &Monitor::setMmHeight);
    connect(inter, &MonitorDBusProxy::RotationChanged, mon, &Monitor::setRotate);
    connect(inter, &MonitorDBusProxy::NameChanged, mon, &Monitor::setName);
    connect(inter, &MonitorDBusProxy::CurrentModeChanged, this, [=](Resolution value) {
        mon->setCurrentMode(value);
        mon->setModeList(inter->modes());
    });
    connect(inter, &MonitorDBusProxy::BestModeChanged, mon, &Monitor::setBestMode);
    connect(inter, &MonitorDBusProxy::CurrentModeChanged, this, [=](Resolution value) {
        if (value.id() == 0) {
            return;
        }
        auto maxWScale = value.width() / 1024.0;
        auto maxHScale = value.height() / 768.0;
        auto maxScale = maxWScale < maxHScale ? maxWScale : maxHScale;
        if ((m_model->uiScale() - maxScale) > 0.01 && maxScale >= 1.0) {
            m_currentScale = 1.0;
            for (int idx = 0; idx * 0.25 + 1.0 <= maxScale; ++idx) {
                m_currentScale = idx * 0.25 + 1.0;
            }
            m_updateScale = true;
        }
    });

    connect(inter, &MonitorDBusProxy::ModesChanged, mon, &Monitor::setModeList);
    connect(inter, &MonitorDBusProxy::RotationsChanged, mon, &Monitor::setRotateList);
    connect(inter, &MonitorDBusProxy::EnabledChanged, mon, &Monitor::setMonitorEnable);
    connect(inter, &MonitorDBusProxy::CurrentRotateModeChanged, mon, &Monitor::setCurrentRotateMode);
    connect(inter, &MonitorDBusProxy::AvailableFillModesChanged, mon, &Monitor::setAvailableFillModes);
    connect(inter, &MonitorDBusProxy::CurrentFillModeChanged, mon, &Monitor::setCurrentFillMode);
    connect(this, &DisplayWorker::requestUpdateModeList, this, [=] {
        mon->setModeList(inter->modes());
    });

    // NOTE: DO NOT using async dbus call. because we need to have a unique name to distinguish each monitor
    mon->setName(inter->name());
    mon->setManufacturer(inter->manufacturer());
    mon->setModel(inter->model());
    QDBusReply<bool> reply = m_displayInter->CanSetBrightnessSync(inter->name());
    mon->setCanBrightness(reply.value());
    mon->setMonitorEnable(inter->enabled());
    mon->setCurrentRotateMode(inter->currentRotateMode());
    mon->setMonitorEnable(inter->enabled());
    mon->setCurrentFillMode(inter->currentFillMode());
    mon->setAvailableFillModes(inter->availableFillModes());
    mon->setPath(path);
    mon->setX(inter->x());
    mon->setY(inter->y());
    mon->setW(inter->width());
    mon->setH(inter->height());
    mon->setRotate(inter->rotation());
    mon->setCurrentMode(inter->currentMode());
    mon->setBestMode(inter->bestMode());
    mon->setModeList(inter->modes());
    if (m_model->isRefreshRateEnable() == false) {
        for (auto resolutionModel : mon->modeList()) {
            if (qFuzzyCompare(resolutionModel.rate(), 0.0) == false) {
                m_model->setRefreshRateEnable(true);
            }
        }
    }
    mon->setRotateList(inter->rotations());
    mon->setMmWidth(inter->mmWidth());
    mon->setMmHeight(inter->mmHeight());

    if (!m_model->brightnessMap().isEmpty()) {
        mon->setBrightness(m_model->brightnessMap()[mon->name()]);
    }
    updateMonitorWallpaper(mon);
    m_model->monitorAdded(mon);
    m_monitors.insert(mon, inter);
}

void DisplayWorker::monitorRemoved(const QString &path)
{
    Monitor *monitor = nullptr;
    for (auto it(m_monitors.cbegin()); it != m_monitors.cend(); ++it) {
        if (it.key()->path() == path) {
            monitor = it.key();
            break;
        }
    }
    if (!monitor)
        return;

    m_model->monitorRemoved(monitor);

    m_monitors[monitor]->deleteLater();
    m_monitors.remove(monitor);

    monitor->deleteLater();
}

static inline Resolution createResolutionFromMode(WQt::OutputMode *mode)
{
    static int idcount = 0;
    Resolution res;
    if (!mode) {
        res.m_id = 0;
        return res;
    }
    res.m_id = ++idcount;
    res.m_width = mode->size().width();
    res.m_height = mode->size().height();
    res.m_rate = mode->refreshRate() * 0.001;
    return res;
}

void DisplayWorker::wlMonitorAdded(WQt::OutputHead *head)
{
    Monitor *mon = new Monitor(this);

    connect(head, &WQt::OutputHead::finished, this, [head, this]() {
        wlMonitorRemoved(head);
    });

    connect(head, &WQt::OutputHead::changed, mon, [this, mon, head](WQt::OutputHead::Property type) {
        switch (type) {
        case WQt::OutputHead::Name:
            mon->setName(head->property(WQt::OutputHead::Name).toString());
            break;
        case WQt::OutputHead::PhysicalSize: {
            auto physicalSize = head->property(WQt::OutputHead::PhysicalSize).toSize();
            mon->setMmWidth(physicalSize.width());
            mon->setMmHeight(physicalSize.height());
            break;
        }
        case WQt::OutputHead::Modes: {
            ResolutionList resolutionList;
            for (auto *mode : head->property(WQt::OutputHead::Modes).value<QList<WQt::OutputMode *>>()) {
                Resolution res = createResolutionFromMode(mode);
                resolutionList << res;
                if (mode->isPreferred()) {
                    mon->setBestMode(res);
                }
            }
            mon->setModeList(resolutionList);
            break;
        }
        case WQt::OutputHead::CurrentMode: {
            auto *rawMode = head->property(WQt::OutputHead::CurrentMode).value<WQt::OutputMode *>();
            Resolution currentRes = createResolutionFromMode(rawMode);
            if (currentRes.id() != 0) {
                mon->setCurrentMode(currentRes);
                mon->setW(currentRes.width());
                mon->setH(currentRes.height());
            }

            ResolutionList resolutionList;
            for (auto *mode : head->property(WQt::OutputHead::Modes).value<QList<WQt::OutputMode *>>()) {
                resolutionList << createResolutionFromMode(mode);
            }
            mon->setModeList(resolutionList);
            break;
        }
        case WQt::OutputHead::Position: {
            const QPoint pos = head->property(WQt::OutputHead::Position).toPoint();
            mon->setX(pos.x());
            mon->setY(pos.y());
            break;
        }
        case WQt::OutputHead::Transform:
            mon->setRotate(wlRotate2dcc(head->property(WQt::OutputHead::Transform).toInt()));
            break;
        case WQt::OutputHead::Scale:
            mon->setScale(head->property(WQt::OutputHead::Scale).toFloat());
            break;
        case WQt::OutputHead::Enabled:
            mon->setMonitorEnable(head->property(WQt::OutputHead::Enabled).toBool());
            updateTreelandDisplayMode();
            // Re-enabling may outlive a terminal invalid_output control.
            if (mon->enable()) {
                updateControl();
            }
            break;
        case WQt::OutputHead::Make:
            mon->setManufacturer(head->property(WQt::OutputHead::Make).toString());
            break;
        case WQt::OutputHead::Model:
            mon->setModel(head->property(WQt::OutputHead::Model).toString());
            break;
        case WQt::OutputHead::Description:
        case WQt::OutputHead::SerialNumber:
            // Not handle
        default:
            break;
        }
    });

    // TODO: where to get UI Scale for model
    m_model->setUIScale(head->property(WQt::OutputHead::Scale).toFloat());
    mon->setScale(head->property(WQt::OutputHead::Scale).toFloat());

    // NOTE: we need to have a unique name to distinguish each monitor
    mon->setName(head->property(WQt::OutputHead::Name).toString());
    mon->setManufacturer(head->property(WQt::OutputHead::Make).toString());
    mon->setModel(head->property(WQt::OutputHead::Model).toString());
    mon->setMonitorEnable(head->property(WQt::OutputHead::Enabled).toBool());
    mon->setCanBrightness(true);

    mon->setX(head->property(WQt::OutputHead::Position).toPoint().x());
    mon->setY(head->property(WQt::OutputHead::Position).toPoint().y());

    mon->setRotateList({ Monitor::RotationNormal, Monitor::Rotation90, Monitor::Rotation180, Monitor::Rotation270 });
    mon->setRotate(wlRotate2dcc(head->property(WQt::OutputHead::Transform).toInt()));

    Resolution currentRes = createResolutionFromMode(head->property(WQt::OutputHead::CurrentMode).value<WQt::OutputMode *>());
    if (currentRes.id() != 0) { // 0 is invalid
        mon->setCurrentMode(currentRes);
        mon->setW(currentRes.width());
        mon->setH(currentRes.height());
    }

    ResolutionList resolutionList;
    for (auto *mode : head->property(WQt::OutputHead::Modes).value<QList<WQt::OutputMode *>>()) {
        Resolution res = createResolutionFromMode(mode);
        resolutionList << res;
        if (mode->isPreferred()) {
            mon->setBestMode(res);
        }
    }
    mon->setModeList(resolutionList);

    if (m_model->isRefreshRateEnable() == false) {
        for (auto resolutionModel : mon->modeList()) {
            if (qFuzzyCompare(resolutionModel.rate(), 0.0) == false) {
                m_model->setRefreshRateEnable(true);
            }
        }
    }

    auto physicalSize = head->property(WQt::OutputHead::PhysicalSize).toSize();
    mon->setMmWidth(physicalSize.width());
    mon->setMmHeight(physicalSize.height());

    m_model->monitorAdded(mon);
    m_wl_monitors.insert(mon, head);
    updateControl();

#if GAMMA_SUPPORT
    auto *gammaMgr = m_reg->gammaControlManager();
    auto *gammaEffect = new DFL::GammaEffects(gammaMgr->getGammaControl(op->get()));
    auto *effectsConfig = new DFL::GammaEffectsConfig;
    effectsConfig->mode = 0x8EC945;
    effectsConfig->gamma = 0.5;
    effectsConfig->brightness = 0.3;
    effectsConfig->minTemp = 4000;
    effectsConfig->maxTemp = 6500;
    effectsConfig->temperature = 6500;
    effectsConfig->latitude = 0; // How to get
    effectsConfig->longitude = 0;
    effectsConfig->sunrise = QTime(6, 30, 0);
    effectsConfig->sunset = QTime(18, 30, 0);
    effectsConfig->whitepoint = { 0, 0, 0 };

    // gammaEffect->setConfiguration(config);
    m_wl_gammaEffects->insert(mon, gammaEffect);
    m_wl_gammaConfig->insert(mon, effectsConfig);
#endif
}

void DisplayWorker::clearAllMonitors()
{
    // The OutputManager already destroyed its OutputHead objects (clearHeads
    // calls qDeleteAll without emitting finished), so we must not touch them
    // here — only drop our own per-monitor state and the model's list.
    const auto monitors = m_wl_monitors.keys();
    m_wl_monitors.clear();
    m_treelandBackup.clear();

    for (auto *monitor : monitors) {
        if (!monitor)
            continue;

        m_model->monitorRemoved(monitor);

        const auto controlContext = m_control_monitors.take(monitor);
        if (controlContext.control)
            controlContext.control->deleteLater();

        monitor->deleteLater();
    }

    m_pendingMerge = false;
    m_pendingPrimaryName.clear();
    m_pendingBrightness.clear();
    m_pendingColorTemperature.clear();
    m_outputGroupSignature.clear();

    // The QScreen→wl_output cache and the thumbnail waiters are keyed by
    // objects the compositor just invalidated. Qt may reuse a QScreen for a
    // fresh output after the restart, so keeping entries here would pair a new
    // screen with a dead wl_output proxy. The thumbnail list holds QPointers
    // that are already nulled by the monitor removals above; drop the entries
    // so a later request starts a new generation.
    m_screen_outputs.clear();
    m_videoWallpaperMonitors.clear();

    // The uuid mappings are keyed by the head pointers we just dropped, and
    // pointers get recycled across compositor restarts. The manager clears
    // itself when its own global goes inactive, but it can stay active while
    // only the output-management global disappears.
    if (m_uuidHeadMgr)
        m_uuidHeadMgr->reset();

    updateOutputGroups();
    updateTreelandDisplayMode();
}

void DisplayWorker::wlMonitorRemoved(WQt::OutputHead *head)
{
    Monitor *monitor = nullptr;
    for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
        if (it.value() == head) {
            monitor = it.key();
            break;
        }
    }
    if (!monitor) {
        return;
    }

    m_model->monitorRemoved(monitor);

#if GAMMA_SUPPORT
    // delete m_wl_gammaConfig[monitor];
    // delete m_wl_gammaEffects[monitor];
#endif
    if (m_uuidHeadMgr)
        m_uuidHeadMgr->removeHead(head->get());
    m_treelandBackup.remove(head);
    head->deleteLater();

    m_wl_monitors.remove(monitor);
    const auto controlContext = m_control_monitors.take(monitor);
    if (controlContext.control)
        controlContext.control->deleteLater();
    // The monitor is gone: drop the requests it was still waiting for. The
    // pending maps are keyed by Monitor*, so leaving an entry behind would
    // never be replayed and would only leak.
    m_pendingBrightness.remove(monitor);
    m_pendingColorTemperature.remove(monitor);

    monitor->deleteLater();

    // The head may have been a group source or mirror.
    updateOutputGroups();
    updateTreelandDisplayMode();
}

void DisplayWorker::screenAdded(QScreen *screen)
{
    if (!screen)
        return;

    auto *output = WQt::Utils::wlOutputFromQScreen(screen);
    if (!output) {
        // Qt creates a placeholder screen when the compositor has no output
        return;
    }

    m_screen_outputs.insert(screen, output);

    if (!m_pendingSwitch.active && !m_model->switching())
        ensureWallpaperContext(screen);
    updateControl();
}

void DisplayWorker::screenRemoved(QScreen *screen)
{
    auto *output = m_screen_outputs.take(screen);
    if (!output)
        return;

    // Control contexts are cleaned up in wlMonitorRemoved(); wallpaper uses
    // wl_output addressing and must be released before Qt destroys the proxy.
    if (m_wallpaperMgr)
        m_wallpaperMgr->removeWallpaper(output);
}

void DisplayWorker::updateControl()
{
    if (!m_treelandOutputMgr || !m_treelandOutputMgr->isActive())
        return;

    for (auto monIt(m_wl_monitors.cbegin()); monIt != m_wl_monitors.cend(); ++monIt) {
        Monitor *monitor = monIt.key();
        auto *head = monIt.value()->get();
        QString uuid = m_uuidHeadMgr ? m_uuidHeadMgr->uuidForHead(head) : QString();
        if (uuid.isEmpty())
            continue;

        if (!m_control_monitors.contains(monitor)) {
            auto *control = m_treelandOutputMgr->getPictureControl(uuid);
            if (!control)
                continue;

            connect(control, &WQt::ColorControl::brightnessChanged, this, [this, monitor, control](double brightness) {
                // Fold the reported value into the model first, then mark the
                // control ready so a replay never runs on a stale model.
                onBrightnessChanged(control, brightness);
                markControlReady(monitor, control);
            });
            connect(control, &WQt::ColorControl::colorTemperatureChanged, this, [this, monitor, control](uint32_t temperature) {
                // Ignore queued events from a replaced control.
                const auto ctxIt = m_control_monitors.find(monitor);
                if (ctxIt == m_control_monitors.end() || ctxIt.value().control != control) {
                    return;
                }
                if (ctxIt.value().ignoreNextColorTemperature) {
                    // Pre-request value; a newer request is already in flight.
                    ctxIt.value().ignoreNextColorTemperature = false;
                    markControlReady(monitor, control);
                    return;
                }
                // This event carries the output's authoritative color
                // temperature, so update the model before declaring the
                // control ready and do not replay the model back onto it.
                m_model->setColorTemperature(toColorTempPos(temperature));
                markControlReady(monitor, control);
            });
            connect(control, &WQt::ColorControl::result, this, [this, monitor, control](uint32_t result) {
                switch (result) {
                case TREELAND_OUTPUT_PICTURE_CONTROL_V2_COMMIT_RESULT_SUCCESS:
                    markControlReady(monitor, control);
                    break;
                case TREELAND_OUTPUT_PICTURE_CONTROL_V2_COMMIT_RESULT_INVALID_OUTPUT: {
                    // invalid_output is terminal for this object: the uuid no
                    // longer identifies a live enabled output (it happens when
                    // the control was created while the output was a mirror in
                    // copy mode). Destroy it; the group/head events are what
                    // create a new one once the output is live again.
                    const auto ctxIt = m_control_monitors.constFind(monitor);
                    if (ctxIt != m_control_monitors.cend() && ctxIt.value().control == control) {
                        m_control_monitors.erase(ctxIt);
                        control->deleteLater();
                    }
                    break;
                }
                case TREELAND_OUTPUT_PICTURE_CONTROL_V2_COMMIT_RESULT_FAILED:
                case TREELAND_OUTPUT_PICTURE_CONTROL_V2_COMMIT_RESULT_UNSUPPORTED:
                    // The object stays valid but the value was not applied.
                    qCWarning(DdcDisplayWorker) << "commit rejected for" << monitor->name()
                                                << "kind"
                                                << (result == TREELAND_OUTPUT_PICTURE_CONTROL_V2_COMMIT_RESULT_FAILED
                                                            ? "failed"
                                                            : "unsupported");
                    break;
                }
            });
            m_control_monitors.insert(monitor, { control });
        }
    }
}

void DisplayWorker::markControlReady(Monitor *monitor, WQt::ColorControl *control)
{
    if (!monitor || !control)
        return;
    // Only the registered object counts: a control replaced by a layout
    // rebuild may still deliver a queued event.
    const auto ctxIt = m_control_monitors.find(monitor);
    if (ctxIt == m_control_monitors.end() || ctxIt.value().control != control)
        return;

    // A live event on the object means the compositor has it bound to an
    // enabled output, so committing values on it is safe from now on.
    if (ctxIt.value().ready)
        return;
    ctxIt.value().ready = true;

    // Replay only what the user actually asked for while no control was
    // usable. The model value is not echoed back: it is seeded from the
    // compositor and can still be uninitialized (0) at this point.
    const auto tempIt = m_pendingColorTemperature.constFind(monitor);
    if (tempIt != m_pendingColorTemperature.cend()) {
        const uint temp = tempIt.value();
        m_pendingColorTemperature.erase(tempIt);
        // Drop the pre-request value the compositor may still deliver.
        ctxIt.value().ignoreNextColorTemperature = true;
        control->setColorTemperature(temp);
    }

    // Brightness coming from the event is the compositor's current value, but
    // a brightness the user requested while the control was unusable still
    // has to be pushed.
    const auto pendingIt = m_pendingBrightness.constFind(monitor);
    if (pendingIt == m_pendingBrightness.cend())
        return;
    const double pending = pendingIt.value();
    m_pendingBrightness.erase(pendingIt);
    control->setBrightness(pending * 100.0);
}

void DisplayWorker::onUuidChanged()
{
    updateControl();
    // The initial primary output can arrive before the head UUIDs.
    updatePrimaryOutput();

    if (!m_pendingPrimaryName.isEmpty())
        setPrimary(m_pendingPrimaryName);

    // A merge request was deferred because some uuid had not arrived yet;
    // retry it now that a new uuid has been received.
    bool merged = false;
    if (m_pendingMerge) {
        if (createMergeGroup()) {
            m_pendingMerge = false;
            merged = true;
        }
    }

    if (merged)
        return;

    // Groups arrive before their uuids, so the group state could not be folded
    // into monitor names and the mode could not be resolved when it was
    // received. Recompute both now that one more uuid is known: the display
    // mode depends on the group source resolving to a live monitor.
    updateOutputGroups();
    updateTreelandDisplayMode();

    // A compositor restart drops every control object while the group layout
    // stays identical, so the signature check below cannot notice it. Recreate
    // unconditionally: updateControl() skips monitors that already have one.
    updateControl();
    rebuildControlsForGroupLayout();
}

QString DisplayWorker::uuidToMonitorName(const QString &uuid) const
{
    if (uuid.isEmpty() || !m_uuidHeadMgr)
        return {};

    auto *head = m_uuidHeadMgr->headForUuid(uuid);
    if (!head)
        return {};

    for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
        if (it.value()->get() == head)
            return it.key()->name();
    }
    return {};
}

void DisplayWorker::setAmbientLightAdjustBrightness(bool able)
{
    m_displayInter->setAmbientLightAdjustBrightness(able);
}

void DisplayWorker::initAutoBacklight()
{
    if (!m_displayInter)
        return;

    // 读取自动亮度支持状态
    bool supported = m_displayInter->autoBrightnessSupported();
    m_model->setAutoBacklightSupported(supported);

    // 读取自动亮度启用状态
    bool enabled = m_displayInter->autoBrightnessEnabled();
    m_model->setAutoBacklightEnabled(enabled);

    // 获取内置屏幕名称
    QString builtinName = m_displayInter->GetBuiltinMonitorName();
    if (!builtinName.isEmpty()) {
        m_model->setBuiltinMonitorName(builtinName);
    }

    // 连接信号
    connect(m_displayInter, &DisplayDBusProxy::AutoBrightnessSupportedChanged, m_model, &DisplayModel::setAutoBacklightSupported);
    connect(m_displayInter, &DisplayDBusProxy::AutoBrightnessEnabledChanged, m_model, &DisplayModel::setAutoBacklightEnabled);
    connect(m_model, &DisplayModel::requestSetAutoBacklightEnable, this, &DisplayWorker::setAutoBacklightEnabled);
}

void DisplayWorker::setAutoBacklightEnabled(const bool value)
{
    if (!m_displayInter)
        return;

    QDBusPendingReply<> reply = m_displayInter->SetAutoBrightnessEnabled(value);
    reply.waitForFinished();
    if (reply.isError()) {
        qCWarning(DdcDisplayWorker) << "Set auto brightness enabled failed, error: " << reply.error().message();
    } else {
        qCInfo(DdcDisplayWorker) << "Set `AutoBrightnessEnabled`, value: " << value;
    }
}

void DisplayWorker::setTouchScreenAssociation(const QString &monitor, const QString &touchscreenUUID)
{
    m_displayInter->AssociateTouch(monitor, touchscreenUUID);
}

void DisplayWorker::setMonitorResolutionBySize(Monitor *mon, const int width, const int height)
{
    if (m_pendingSwitch.active) {
        return;
    }
    m_model->setmodeChanging(true);
    if (WQt::Utils::isTreeland()) {
        auto *opCfg = m_outputMgr ? m_outputMgr->createConfiguration() : nullptr;
        if (!opCfg)
            return;

        for (auto it(m_wl_monitors.cbegin()); it != m_wl_monitors.cend(); ++it) {
            if (!it.key()->enable()) {
                opCfg->disableHead(it.value());
                continue;
            }
            auto *cfgHead = opCfg->enableHead(it.value());
            if (it.key() == mon)
                cfgHead->setCustomMode({ width, height }, mon->currentMode().rate());
        }
        opCfg->apply();
    } else {
        MonitorDBusProxy *inter = m_monitors.value(mon);
        Q_ASSERT(inter);

        QDBusPendingCall call = inter->SetModeBySize(static_cast<ushort>(width), static_cast<ushort>(height));
        QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [=] {
            if (call.isError()) {
                qCDebug(DdcDisplayWorker) << call.error().message();
            }
            watcher->deleteLater();
        });
        watcher->waitForFinished();
    }
}

void DisplayWorker::setConcatScreenMode(bool enable)
{
    if (WQt::Utils::isTreeland()) {
        return;
    }

    qCDebug(DdcDisplayWorker) << "[ConcatScreen] setConcatScreenMode" << enable;
    QDBusPendingReply<> reply = m_displayInter->SetConcatScreen(enable);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(reply, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, enable](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<> r = *w;
        if (r.isError()) {
            qCWarning(DdcDisplayWorker) << "[ConcatScreen] setConcatScreenMode failed:" << r.error().message();
            m_model->setIsConcatScreenMode(m_displayInter->isConcatScreenEnabled());
        } else {
            m_model->setIsConcatScreenMode(enable);
        }
        w->deleteLater();
    });
}

void DisplayWorker::updateConcatScreenMode()
{
    if (WQt::Utils::isTreeland()) {
        return;
    }

    qCDebug(DdcDisplayWorker) << "[ConcatScreen] updateConcatScreenMode via DBus property";
    m_model->setIsConcatScreenMode(m_displayInter->isConcatScreenEnabled());
}

QString DisplayWorker::resolveVideoThumbnail(const QString &videoPath, Monitor *monitor)
{
    QDir liveDir(SysLiveWallpaperDir);
    if (liveDir.exists()) {
        QFile metaFile(liveDir.absoluteFilePath("metadata.json"));
        if (metaFile.open(QIODevice::ReadOnly)) {
            QJsonParseError parseErr;
            QJsonDocument doc = QJsonDocument::fromJson(metaFile.readAll(), &parseErr);
            metaFile.close();
            if (parseErr.error != QJsonParseError::NoError || !doc.isArray()) {
                qCWarning(DdcDisplayWorker) << "metadata.json parse error:" << parseErr.errorString();
            } else {
                for (const auto &entry : doc.array()) {
                    QJsonObject obj = entry.toObject();
                    QString videoAbsPath = liveDir.absoluteFilePath(obj.value("path").toString());
                    if (videoAbsPath == videoPath) {
                        QString thumbnailRel = obj.value("thumbnail").toString();
                        if (!thumbnailRel.isEmpty()) {
                            QString thumbAbsPath = liveDir.absoluteFilePath(thumbnailRel);
                            if (QFile::exists(thumbAbsPath)) {
                                return thumbAbsPath;
                            }
                        }
                        break;
                    }
                }
            }
        }
    }

    const QString cachePath = DccWallpaperThumbnail::cachePath(videoPath);

    if (QFile::exists(cachePath)) {
        return cachePath;
    }

    if (m_videoWallpaperMonitors.contains(videoPath)) {
        m_videoWallpaperMonitors[videoPath].append(monitor);
        return videoPath;
    }

    m_videoWallpaperMonitors[videoPath] = { monitor };

    QPointer<DisplayWorker> guard(this);
    (void)QtConcurrent::run([guard, videoPath]() {
        const QString thumbnailPath = DccWallpaperThumbnail::generate(videoPath);
        if (guard)
            Q_EMIT guard->videoThumbnailReady(videoPath, thumbnailPath);
    });

    return videoPath;
}
