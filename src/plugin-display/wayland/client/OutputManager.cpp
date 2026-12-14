// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "OutputManager.h"

#include "WayQtLogging.h"

#include <wayland-client.h>

#include <QCoreApplication>
#include <QDebug>
#include <QLoggingCategory>
#include <QPointer>

/**
 * Output Manager
 * This is the beginning of all our operations.
 * Bound as a Qt Wayland client extension.
 */

WQt::OutputManager::OutputManager(QObject *parent)
    : QWaylandClientExtensionTemplate<WQt::OutputManager>(2)
{
    setParent(parent);
    connect(this, &WQt::OutputManager::activeChanged, this, [this] {
        if (!isActive())
            clearHeads();
    });
}

WQt::OutputManager::~OutputManager()
{
    clearHeads();
}

WQt::OutputManager *WQt::OutputManager::instance()
{
    static QPointer<OutputManager> s_instance;
    if (!s_instance) {
        s_instance = new OutputManager(QCoreApplication::instance());
    }
    return s_instance;
}

QList<WQt::OutputHead *> WQt::OutputManager::heads()
{
    return mHeads;
}

WQt::OutputConfiguration *WQt::OutputManager::createConfiguration()
{
    // The extension holds no bound proxy until activeChanged reports it active,
    // and loses it again once the compositor removes the global.
    if (!isActive()) {
        qCWarning(DccWayQt) << "OutputManager is not active, cannot create a configuration";
        return nullptr;
    }

    qCDebug(DccWayQt) << "OutputManager::createConfiguration serial:" << mSerial;
    return new WQt::OutputConfiguration(QtWayland::zwlr_output_manager_v1::create_configuration(mSerial),
                                        mSerial, this);
}

void WQt::OutputManager::stop()
{
    qCDebug(DccWayQt) << "OutputManager::stop";
    QtWayland::zwlr_output_manager_v1::stop();
}

::zwlr_output_manager_v1 *WQt::OutputManager::get()
{
    return object();
}

void WQt::OutputManager::zwlr_output_manager_v1_head(struct ::zwlr_output_head_v1 *head)
{
    auto *opHead = new WQt::OutputHead(head, this);

    mHeads << opHead;
    qCInfo(DccWayQt) << "OutputHead added:" << opHead << "total:" << mHeads.count();
    connect(opHead, &WQt::OutputHead::finished, this, [this, opHead]() {
        mHeads.removeAll(opHead);
        opHead->deleteLater();
    });

    Q_EMIT headAttached(opHead);
}

void WQt::OutputManager::zwlr_output_manager_v1_done(uint32_t serial)
{
    mSerial = serial;
    qCDebug(DccWayQt) << "OutputManager::done serial:" << serial;

    Q_EMIT done();
}

void WQt::OutputManager::zwlr_output_manager_v1_finished()
{
    qCDebug(DccWayQt) << "OutputManager::finished";
    clearHeads();
}

void WQt::OutputManager::clearHeads()
{
    const auto oldHeads = mHeads;
    mHeads.clear();
    qDeleteAll(oldHeads);
}

/**
 * Output Head
 * Heads are obtained from OutputManager class, via signals,
 * or via OutputManager::heads() function;
 */

WQt::OutputHead::OutputHead(struct ::zwlr_output_head_v1 *head, QObject *parent)
    : QObject(parent)
    , QtWayland::zwlr_output_head_v1(head)
{
}

WQt::OutputHead::~OutputHead()
{
    // The protocol forbids release() after finished: the compositor already
    // destroyed the object, and the proxy is gone with it.
    if (isInitialized() && !mFinished && version() >= 3)
        release();
}

QVariant WQt::OutputHead::property(WQt::OutputHead::Property prop)
{
    if (prop == WQt::OutputHead::Modes) {
        return QVariant::fromValue<QList<WQt::OutputMode *>>(mModes);
    }

    if (prop == WQt::OutputHead::CurrentMode) {
        return QVariant::fromValue<WQt::OutputMode *>(mCurrentMode);
    }

    return mPropsMap.value(static_cast<int>(prop));
}

::zwlr_output_head_v1 *WQt::OutputHead::get()
{
    return object();
}

QString WQt::OutputHead::name() const
{
    return mPropsMap.value(WQt::OutputHead::Name).toString();
}

void WQt::OutputHead::zwlr_output_head_v1_name(const QString &name)
{
    mPropsMap[WQt::OutputHead::Name] = name;
    Q_EMIT changed(WQt::OutputHead::Name);
}

void WQt::OutputHead::zwlr_output_head_v1_description(const QString &description)
{
    mPropsMap[WQt::OutputHead::Description] = description;
    Q_EMIT changed(WQt::OutputHead::Description);
}

void WQt::OutputHead::zwlr_output_head_v1_physical_size(int32_t width, int32_t height)
{
    mPropsMap[WQt::OutputHead::PhysicalSize] = QSize(width, height);
    Q_EMIT changed(WQt::OutputHead::PhysicalSize);
}

void WQt::OutputHead::zwlr_output_head_v1_mode(struct ::zwlr_output_mode_v1 *mode)
{
    auto *opMode = new WQt::OutputMode(mode, this);
    connect(opMode, &WQt::OutputMode::finished, this, [this, opMode]() {
        mModes.removeAll(opMode);
        if (mCurrentMode == opMode) {
            mCurrentMode = nullptr;
            Q_EMIT changed(WQt::OutputHead::CurrentMode);
        }
        Q_EMIT changed(WQt::OutputHead::Modes);
        opMode->deleteLater();
    });
    mModes << opMode;

    Q_EMIT changed(WQt::OutputHead::Modes);
}

void WQt::OutputHead::zwlr_output_head_v1_enabled(int32_t enabled)
{
    mPropsMap[WQt::OutputHead::Enabled] = enabled != 0;
    Q_EMIT changed(WQt::OutputHead::Enabled);
}

void WQt::OutputHead::zwlr_output_head_v1_current_mode(struct ::zwlr_output_mode_v1 *mode)
{
    mCurrentMode = nullptr;
    for (auto *m : mModes) {
        if (m->get() == mode) {
            mCurrentMode = m;
            break;
        }
    }
    qCDebug(DccWayQt) << "OutputHead current_mode:" << this << "raw:" << mode
                      << "resolved:" << mCurrentMode << "mModes:" << mModes.size()
                      << "size:" << (mCurrentMode ? mCurrentMode->size() : QSize())
                      << "refresh:" << (mCurrentMode ? mCurrentMode->refreshRate() : 0);
    if (!mCurrentMode) {
        qCWarning(DccWayQt) << "OutputHead current_mode unresolved for raw mode" << mode
                            << "on head" << this;
    }

    Q_EMIT changed(WQt::OutputHead::CurrentMode);
}

void WQt::OutputHead::zwlr_output_head_v1_position(int32_t x, int32_t y)
{
    mPropsMap[WQt::OutputHead::Position] = QPoint(x, y);
    Q_EMIT changed(WQt::OutputHead::Position);
}

void WQt::OutputHead::zwlr_output_head_v1_transform(int32_t transform)
{
    mPropsMap[WQt::OutputHead::Transform] = transform;
    Q_EMIT changed(WQt::OutputHead::Transform);
}

void WQt::OutputHead::zwlr_output_head_v1_scale(wl_fixed_t scale)
{
    mPropsMap[WQt::OutputHead::Scale] = wl_fixed_to_double(scale);
    Q_EMIT changed(WQt::OutputHead::Scale);
}

void WQt::OutputHead::zwlr_output_head_v1_finished()
{
    mFinished = true;
    Q_EMIT finished();
}

void WQt::OutputHead::zwlr_output_head_v1_make(const QString &make)
{
    mPropsMap[WQt::OutputHead::Make] = make;
    Q_EMIT changed(WQt::OutputHead::Make);
}

void WQt::OutputHead::zwlr_output_head_v1_model(const QString &model)
{
    mPropsMap[WQt::OutputHead::Model] = model;
    Q_EMIT changed(WQt::OutputHead::Model);
}

void WQt::OutputHead::zwlr_output_head_v1_serial_number(const QString &serialNumber)
{
    mPropsMap[WQt::OutputHead::SerialNumber] = serialNumber;
    Q_EMIT changed(WQt::OutputHead::SerialNumber);
}

void WQt::OutputHead::zwlr_output_head_v1_adaptive_sync(uint32_t state)
{
    Q_UNUSED(state)
}

/**
 * Output Mode
 * This describes a mode of an output head.
 * Obtained from OutputHead::property( Modes )
 * or from OutputHead::property( CurrentMode )
 */

WQt::OutputMode::OutputMode(struct ::zwlr_output_mode_v1 *mode, QObject *parent)
    : QObject(parent)
    , QtWayland::zwlr_output_mode_v1(mode)
{
}

WQt::OutputMode::~OutputMode()
{
    if (isInitialized() && !mFinished && version() >= 3)
        release();
}

QSize WQt::OutputMode::size()
{
    return mSize;
}

int32_t WQt::OutputMode::refreshRate()
{
    return mRefreshRate;
}

bool WQt::OutputMode::isPreferred()
{
    return mIsPreferred;
}

::zwlr_output_mode_v1 *WQt::OutputMode::get()
{
    return object();
}

void WQt::OutputMode::zwlr_output_mode_v1_size(int32_t width, int32_t height)
{
    mSize = QSize(width, height);
    Q_EMIT sizeChanged(mSize);
}

void WQt::OutputMode::zwlr_output_mode_v1_refresh(int32_t refresh)
{
    mRefreshRate = refresh;
    Q_EMIT refreshRateChanged(refresh);
}

void WQt::OutputMode::zwlr_output_mode_v1_preferred()
{
    mIsPreferred = true;
    Q_EMIT setAsPreferred();
}

void WQt::OutputMode::zwlr_output_mode_v1_finished()
{
    mFinished = true;
    Q_EMIT finished();
}

/**
 * Output Configuration
 * We can configure all the outputs using this object
 * Obtained from OutputManager::createConfiguration()
 */

WQt::OutputConfiguration::OutputConfiguration(struct ::zwlr_output_configuration_v1 *config,
                                                uint32_t serial, QObject *parent)
    : QObject(parent)
    , QtWayland::zwlr_output_configuration_v1(config)
    , mSerial(serial)
{
}

WQt::OutputConfiguration::~OutputConfiguration()
{
    if (isInitialized())
        QtWayland::zwlr_output_configuration_v1::destroy();
}

WQt::OutputConfigurationHead *WQt::OutputConfiguration::enableHead(WQt::OutputHead *head)
{
    qCDebug(DccWayQt) << "OutputConfiguration::enableHead";
    return new WQt::OutputConfigurationHead(QtWayland::zwlr_output_configuration_v1::enable_head(head->get()), this);
}

void WQt::OutputConfiguration::disableHead(WQt::OutputHead *head)
{
    qCDebug(DccWayQt) << "OutputConfiguration::disableHead";
    QtWayland::zwlr_output_configuration_v1::disable_head(head->get());
}

void WQt::OutputConfiguration::apply()
{
    qCDebug(DccWayQt) << "OutputConfiguration::apply";
    QtWayland::zwlr_output_configuration_v1::apply();
}

void WQt::OutputConfiguration::test()
{
    qCDebug(DccWayQt) << "OutputConfiguration::test";
    QtWayland::zwlr_output_configuration_v1::test();
}

void WQt::OutputConfiguration::zwlr_output_configuration_v1_succeeded()
{
    qCDebug(DccWayQt) << "OutputConfiguration::succeeded";
    Q_EMIT succeeded();
}

void WQt::OutputConfiguration::zwlr_output_configuration_v1_failed()
{
    qCWarning(DccWayQt) << "OutputConfiguration::failed";
    Q_EMIT failed();
}

void WQt::OutputConfiguration::zwlr_output_configuration_v1_cancelled()
{
    qCDebug(DccWayQt) << "OutputConfiguration::cancelled";
    Q_EMIT canceled();
}

/**
 * Output Configuration Head
 * We can set the resolution and refresh rate for a given head
 * Obtained from OutputConfiguration::enableHead()
 */

WQt::OutputConfigurationHead::OutputConfigurationHead(struct ::zwlr_output_configuration_head_v1 *configHead, QObject *parent)
    : QObject(parent)
    , QtWayland::zwlr_output_configuration_head_v1(configHead)
{
}

WQt::OutputConfigurationHead::~OutputConfigurationHead()
{
    // zwlr_output_configuration_head_v1 is not a destructor request: the
    // generated wrapper exposes no destroy(), so the C entry point is used.
    if (isInitialized())
        zwlr_output_configuration_head_v1_destroy(object());
}

void WQt::OutputConfigurationHead::setMode(WQt::OutputMode *mode)
{
    qCDebug(DccWayQt) << "OutputConfigurationHead::setMode" << mode->size() << mode->refreshRate();
    QtWayland::zwlr_output_configuration_head_v1::set_mode(mode->get());
}

void WQt::OutputConfigurationHead::setCustomMode(QSize size, int32_t refresh)
{
    qCDebug(DccWayQt) << "OutputConfigurationHead::setCustomMode" << size << refresh;
    QtWayland::zwlr_output_configuration_head_v1::set_custom_mode(size.width(), size.height(), refresh);
}

void WQt::OutputConfigurationHead::setPosition(QPoint pos)
{
    qCDebug(DccWayQt) << "OutputConfigurationHead::setPosition" << pos;
    QtWayland::zwlr_output_configuration_head_v1::set_position(pos.x(), pos.y());
}

void WQt::OutputConfigurationHead::setTransform(int32_t transform)
{
    qCDebug(DccWayQt) << "OutputConfigurationHead::setTransform" << transform;
    QtWayland::zwlr_output_configuration_head_v1::set_transform(transform);
}

void WQt::OutputConfigurationHead::setScale(qreal scale)
{
    qCDebug(DccWayQt) << "OutputConfigurationHead::setScale" << scale;
    QtWayland::zwlr_output_configuration_head_v1::set_scale(wl_fixed_from_double(scale));
}
