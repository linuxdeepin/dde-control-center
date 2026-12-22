//SPDX-FileCopyrightText: 2018 - 2026 UnionTech Software Technology Co., Ltd.
//
//SPDX-License-Identifier: GPL-3.0-or-later
#ifndef DISPLAYWORKER_H
#define DISPLAYWORKER_H

#include "displaydbusproxy.h"
#include "monitor.h"

#include <dtkcore_global.h>

#include <QHash>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>

#define GAMMA_SUPPORT false
/*
 * Disable gamma support for treeland now
 * We can't keep GammaTable when dde-control-center close
 * We need write a daemon in future
 */

DCORE_BEGIN_NAMESPACE
class DConfig;
DCORE_END_NAMESPACE

struct wl_output;

class QScreen;

namespace WQt {
class OutputHead;
class OutputManager;
class TreeLandOutputManager;
class TreelandOutputUuidHead;
class OutputGroupManager;
class WallpaperManager;
class ColorControl;
}

namespace dccV25 {
class DisplayModel;

// Snapshot of one OutputHead's state, used for Treeland backup/revert.
struct TreelandBackupState {
    bool enabled = false;
    // Store the mode specification instead of a WQt::OutputMode pointer.
    // Mode objects can be destroyed/replaced while switching modes and their
    // properties may be updated in place, so the pointer captured at backup
    // time is not a reliable snapshot.
    int modeWidth = 0;
    int modeHeight = 0;
    int modeRefresh = 0; // mHz
    QPoint position;
    double scale = 1.0;
    int transform = 0;
};
class DisplayWorker : public QObject
{
    Q_OBJECT

public:
    explicit DisplayWorker(DisplayModel *model, QObject *parent = nullptr, bool isSync = false);
    ~DisplayWorker() override;

    void active();

    DisplayModel *model() const;

public Q_SLOTS:
    void saveChanges();
    void switchMode(const int mode, const QString &name);
    void setPrimary(const QString &name);
    void setMonitorEnable(Monitor *monitor, const bool enable);
    void applyChanges();
    void setColorTemperatureEnabled(bool enabled);
    void setColorTemperature(int pos);
    void SetMethodAdjustCCT(int mode);
    void setCustomColorTempTimePeriod(const QString &timePeriod);
#ifndef DCC_DISABLE_ROTATE
    void setMonitorRotate(Monitor *mon, const quint16 rotate);
#endif
    void setMonitorResolution(Monitor *mon, const int mode);
    void setMonitorBrightness(Monitor *mon, const double brightness);
    void updateMonitorPosition(const QHash<Monitor *, QPair<int, int>> &monitorPosition);
    void setMonitorPosition(const QHash<Monitor *, QPair<int, int> > monitorPosition);
    void setUiScale(const double value);
    void setIndividualScaling(Monitor *m, const double scaling);
    void setTouchScreenAssociation(const QString &monitor, const QString &touchscreenUUID);
    void setMonitorResolutionBySize(Monitor *mon, const int width, const int height);
    void setAmbientLightAdjustBrightness(bool);
    void setCurrentFillMode(Monitor *mon, const QString fillMode);
    void setAutoBacklightEnabled(const bool value);

    void setConcatScreenMode(bool enable);
    void updateConcatScreenMode();

    void backupConfig();
    void clearBackup();
    void resetBackup();

private Q_SLOTS:
    void onMonitorListChanged(const QList<QDBusObjectPath> &mons);
    void onMonitorsBrightnessChanged(const BrightnessMap &brightness);
    void onGetScaleFinished(QDBusPendingCallWatcher *w);
    void onGetScreenScalesFinished(QDBusPendingCallWatcher *w);

    // for wlroots-based compositors
    void onOutputManagerActive();
    void onTreeLandOutputManagerActive();
    void onOutputGroupManagerActive();
    void onWallpaperManagerActive();
    void onUuidHeadMgrActive();
    void onGroupAdded(const QString &name);
    void onGroupRemoved(const QString &name);
    void onOutputGroupsChanged();
    void onWlOutputManagerDone();
    void onWlMonitorListChanged();
    void updateWallpaper();
    void updateMonitorWallpaper(Monitor *mon);
    void updateWallpaperFromWayland();
    void ensureWallpaperContext(QScreen *screen);
    void onWallpaperChanged(const QString &fileSource, uint32_t sourceType, uint32_t role);
    void updateOutputGroups();

    void onBrightnessChanged(WQt::ColorControl *colorControl, double brightness);
    void initTreeland();
    void onUuidChanged();

private:
    void monitorAdded(const QString &path);
    void monitorRemoved(const QString &path);

    // for wlroots-based compositors
    void wlMonitorAdded(WQt::OutputHead *head);
    void wlMonitorRemoved(WQt::OutputHead *head);
    // Tears down every known monitor + control context without touching the
    // (already invalid) OutputHead objects. Used when the compositor crashes
    // and the wlr-output-management global goes inactive, so that a later
    // reconnect rebuilds the screen list from scratch instead of duplicating
    // the stale monitors.
    void clearAllMonitors();

    void screenAdded(QScreen *screen);
    void screenRemoved(QScreen *screen);

    void updateControl();
    // Marks a control as usable once the compositor reports a live value on
    // it. The caller has already folded the reported value into the model, so
    // only the requests deferred while the control was unusable are replayed.
    // No polling: the protocol sends the current brightness and color
    // temperature right after creating an object for a live output, so those
    // events are the readiness notification.
    void markControlReady(Monitor *monitor, WQt::ColorControl *control);
    // Rebuilds the controls when the output-group layout changed. Returns
    // true when a rebuild was performed.
    bool rebuildControlsForGroupLayout();
    // Applies to ready controls, defers for the rest.
    void applyColorTemperature(uint temp);
    void updatePrimaryOutput();
    void updateTreelandDisplayMode();
    void continueSwitchMode(int mode, const QString &name);
    void commitTransition(const QString &reason);
    bool transitionFinalReady() const;
    bool createMergeGroup();
    void initAutoBacklight();
    QString uuidToMonitorName(const QString &uuid) const;

    uint32_t toColorTemp(int pos);
    int toColorTempPos(uint32_t kelvin);
    // task 264375
    void initCTMData();

    QString resolveVideoThumbnail(const QString &videoPath, Monitor *monitor);

Q_SIGNALS:
    void requestUpdateModeList();
    void videoThumbnailReady(const QString &videoPath, const QString &thumbnailPath);

private:
    struct ColorControlContext
    {
        WQt::ColorControl *control = nullptr;
        // False until the compositor reports a live value on this object.
        // get_picture_control() for a uuid that does not identify a live
        // enabled output still returns an object, but it has no server-side
        // resource: committing a value on it asserts inside the compositor.
        bool ready = false;
        // Drop the pre-request value reported after a deferred replay.
        bool ignoreNextColorTemperature = false;
    };

    DisplayModel *m_model;
    DisplayDBusProxy *m_displayInter;
    QMap<Monitor *, MonitorDBusProxy *> m_monitors;

    // for wlroots-based compositors
    WQt::OutputManager *m_outputMgr { nullptr };
    WQt::TreeLandOutputManager *m_treelandOutputMgr { nullptr };
    WQt::TreelandOutputUuidHead *m_uuidHeadMgr { nullptr };
    WQt::OutputGroupManager *m_outputGroupMgr { nullptr };
    WQt::WallpaperManager *m_wallpaperMgr { nullptr };
    // wl_output proxy owned by each Qt platform screen, cached so that it is
    // still reachable while handling QGuiApplication::screenRemoved
    QHash<QScreen *, wl_output *> m_screen_outputs;
    QMap<Monitor *, WQt::OutputHead *> m_wl_monitors;
    QMap<Monitor *, ColorControlContext> m_control_monitors;
    QString m_pendingPrimaryName;
    bool m_pendingMerge = false;
    // Pending mode switch waiting for old output groups to dissolve and the
    // compositor to publish a fresh output batch before applying a config.
    struct PendingSwitch {
        bool active = false;
        bool awaitingDone = false;
        bool applySucceeded = false;
        bool applyStarted = false;
        bool groupReady = false;
        int mode = -1;
        QString name;
        QStringList waitGroups;
        uint32_t startSerial = 0;
        uint32_t applySerial = 0;
    };
    PendingSwitch m_pendingSwitch;
    QTimer *m_transitionTimer { nullptr };
    // Brightness requested while the monitor had no usable control; replayed
    // as soon as the compositor reports the output as live.
    QHash<Monitor *, double> m_pendingBrightness;
    // Color temperature requested while the monitor had no usable control.
    // Unlike brightness there is no "current value" to echo: the model is
    // seeded from the compositor and can be uninitialized, so only a request
    // the user actually made is replayed.
    QHash<Monitor *, uint> m_pendingColorTemperature;
    // Last observed output-group layout (group name/source/mirrors), used to
    // rebuild controls only when copy mode actually changes something.
    QStringList m_outputGroupSignature;
#if GAMMA_SUPPORT
    QMap<Monitor *, DFL::GammaEffects *> *m_wl_gammaEffects;
    QMap<Monitor *, DFL::GammaEffectsConfig *> *m_wl_gammaConfig;
#endif

    double m_currentScale;
    bool m_updateScale;
    QTimer *m_timer;
    DTK_CORE_NAMESPACE::DConfig *m_dconfig;
    QString m_displayConfig;

    DTK_CORE_NAMESPACE::DConfig *m_displayDConf;
    int m_tcMaxValue;
    int m_tcMinValue;
    int m_defaultMode;
    QMap<QString, QList<QPointer<Monitor>>> m_videoWallpaperMonitors;

    // Treeland backup snapshot: maps each OutputHead to its pre-change state.
    QMap<WQt::OutputHead *, TreelandBackupState> m_treelandBackup;
};
}

#endif // DISPLAYWORKER_H
