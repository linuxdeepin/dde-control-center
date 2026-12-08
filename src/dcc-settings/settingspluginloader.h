// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 数据进程的插件加载器：只做数据通道需要的事——读元数据判定能力位、
// 加载 .so、创建并激活后端对象。不构建 DccObject 页面树，不碰 QML。
#pragma once

#include "dccfactory.h"

#include <QObject>
#include <QString>
#include <QVariantMap>

namespace dccSettings {

class SettingsPluginLoader : public QObject
{
    Q_OBJECT
public:
    // 后端可用性：请求层据此决定排队还是拒绝
    enum class State {
        NotLoaded,   // 还没尝试加载
        Ready,       // 后端已创建并激活
        NotSupported,// 元数据未声明 get/set，或没有 .so
        Failed,      // 加载或创建失败
    };

    explicit SettingsPluginLoader(const QString &name, const QString &path, QObject *parent = nullptr);
    ~SettingsPluginLoader() override;

    const QString &name() const { return m_name; }
    // 元数据声明的能力位（pluginmeta.json，dlopen 前读取）
    dccV25::DccCapabilities declaredCapabilities() const { return m_declaredCapabilities; }
    State state() const { return m_state; }
    dccV25::DccFactory_v20 *factory() const { return m_factory; }
    bool supportsCapability(dccV25::DccCapability capability) const;

    // 读元数据 → 判定 → dlopen → initialized/create/active。
    // 无数据能力时不会 dlopen。
    void load();
    void unloadBackend();

Q_SIGNALS:
    void stateChanged(SettingsPluginLoader *loader);
    void propertiesChanged(const QVariantMap &properties);
    void dataReady();

private:
    bool readMetadata();
    bool loadLibrary();

private:
    QString m_name;
    QString m_path;
    dccV25::DccFactory_v20 *m_factory = nullptr;
    bool m_ownsFactory = false;
    dccV25::DccCapabilities m_declaredCapabilities;
    State m_state = State::NotLoaded;
    QString m_error;
};

} // namespace dccSettings
