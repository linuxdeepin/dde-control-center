// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "qwayland-wlr-output-management-unstable-v1.h"

#include <QMap>
#include <QObject>
#include <QPoint>
#include <QSize>
#include <QString>
#include <QVariant>
#include <QtWaylandClient/QWaylandClientExtension>

namespace WQt {
class OutputManager;
class OutputHead;
class OutputMode;
class OutputConfiguration;
class OutputConfigurationHead;
} // namespace WQt

class WQt::OutputManager : public QWaylandClientExtensionTemplate<WQt::OutputManager>, public QtWayland::zwlr_output_manager_v1
{
    Q_OBJECT
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)

public:
    OutputManager(QObject *parent = nullptr);
    ~OutputManager() override;

    static OutputManager *instance();

    WQt::OutputConfiguration *createConfiguration();
    QList<WQt::OutputHead *> heads();
    uint32_t serial() const { return mSerial; }

    void stop();

    ::zwlr_output_manager_v1 *get();

protected:
    void zwlr_output_manager_v1_head(struct ::zwlr_output_head_v1 *head) override;
    void zwlr_output_manager_v1_done(uint32_t serial) override;
    void zwlr_output_manager_v1_finished() override;

private:
    void clearHeads();

    uint32_t mSerial = 0;
    QList<WQt::OutputHead *> mHeads;

Q_SIGNALS:
    void headAttached(WQt::OutputHead *);
    void done();
};

class WQt::OutputHead : public QObject, public QtWayland::zwlr_output_head_v1
{
    Q_OBJECT

public:
    enum Property {
        Name = 0xbf278e,
        Description,
        PhysicalSize,
        Modes,
        Enabled,
        CurrentMode,
        Position,
        Transform,
        Scale,
        Make,
        Model,
        SerialNumber,
    };

    OutputHead(struct ::zwlr_output_head_v1 *obj, QObject *parent = nullptr);
    ~OutputHead() override;

    QVariant property(OutputHead::Property);
    ::zwlr_output_head_v1 *get();
    QString name() const;

protected:
    void zwlr_output_head_v1_name(const QString &name) override;
    void zwlr_output_head_v1_description(const QString &description) override;
    void zwlr_output_head_v1_physical_size(int32_t width, int32_t height) override;
    void zwlr_output_head_v1_mode(struct ::zwlr_output_mode_v1 *mode) override;
    void zwlr_output_head_v1_enabled(int32_t enabled) override;
    void zwlr_output_head_v1_current_mode(struct ::zwlr_output_mode_v1 *mode) override;
    void zwlr_output_head_v1_position(int32_t x, int32_t y) override;
    void zwlr_output_head_v1_transform(int32_t transform) override;
    void zwlr_output_head_v1_scale(wl_fixed_t scale) override;
    void zwlr_output_head_v1_finished() override;
    void zwlr_output_head_v1_make(const QString &make) override;
    void zwlr_output_head_v1_model(const QString &model) override;
    void zwlr_output_head_v1_serial_number(const QString &serial_number) override;
    void zwlr_output_head_v1_adaptive_sync(uint32_t state) override;

private:
    QMap<int, QVariant> mPropsMap;
    QList<WQt::OutputMode *> mModes;
    WQt::OutputMode *mCurrentMode = nullptr;
    bool mFinished = false;

Q_SIGNALS:
    void changed(WQt::OutputHead::Property);
    void finished();
};

class WQt::OutputMode : public QObject, public QtWayland::zwlr_output_mode_v1
{
    Q_OBJECT

public:
    OutputMode(struct ::zwlr_output_mode_v1 *obj, QObject *parent = nullptr);
    ~OutputMode() override;

    QSize size();
    int32_t refreshRate();
    bool isPreferred();

    ::zwlr_output_mode_v1 *get();

protected:
    void zwlr_output_mode_v1_size(int32_t width, int32_t height) override;
    void zwlr_output_mode_v1_refresh(int32_t refresh) override;
    void zwlr_output_mode_v1_preferred() override;
    void zwlr_output_mode_v1_finished() override;

private:
    QSize mSize{ 0, 0 };
    int32_t mRefreshRate{ 0 };
    bool mIsPreferred{ false };
    bool mFinished = false;

Q_SIGNALS:
    void sizeChanged(QSize);
    void refreshRateChanged(int32_t);
    void setAsPreferred();
    void finished();
};

class WQt::OutputConfiguration : public QObject, public QtWayland::zwlr_output_configuration_v1
{
    Q_OBJECT

public:
    enum Error {
        AlreadyConfiguredHead = 1,
        UnconfiguredHead = 2,
        AlreadyUsed = 3,
    };

    OutputConfiguration(struct ::zwlr_output_configuration_v1 *obj, uint32_t serial,
                        QObject *parent = nullptr);
    ~OutputConfiguration() override;

    uint32_t serial() const { return mSerial; }

    WQt::OutputConfigurationHead *enableHead(WQt::OutputHead *);
    void disableHead(WQt::OutputHead *);
    void apply();
    void test();

protected:
    void zwlr_output_configuration_v1_succeeded() override;
    void zwlr_output_configuration_v1_failed() override;
    void zwlr_output_configuration_v1_cancelled() override;

private:
    uint32_t mSerial = 0;

Q_SIGNALS:
    void succeeded();
    void failed();
    void canceled();
};

class WQt::OutputConfigurationHead : public QObject, public QtWayland::zwlr_output_configuration_head_v1
{
    Q_OBJECT

public:
    enum Error {
        AlreadySet = 1,
        InvalidMode = 2,
        InvalidCustomMode = 3,
        InvalidTransform = 4,
        InvalidScale = 5,
    };

    OutputConfigurationHead(struct ::zwlr_output_configuration_head_v1 *obj, QObject *parent = nullptr);
    ~OutputConfigurationHead() override;

    void setMode(WQt::OutputMode *);
    void setCustomMode(QSize, int32_t);
    void setPosition(QPoint);
    void setTransform(int32_t);
    void setScale(qreal);
};

Q_DECLARE_METATYPE(QList<WQt::OutputMode *>);
Q_DECLARE_METATYPE(QList<WQt::OutputHead *>);
