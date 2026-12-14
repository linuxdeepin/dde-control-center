// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 数据进程的插件管理：扫描插件目录、创建 loader、按元数据筛选并加载。
// 不构建 DccObject 树，不加载 QML。
#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

namespace dccSettings {

class SettingsPluginLoader;

class SettingsPluginManager : public QObject
{
    Q_OBJECT
public:
    explicit SettingsPluginManager(QObject *parent = nullptr);
    ~SettingsPluginManager() override;

    static bool installTranslator(const QString &name, bool optional = false);

    // 扫描 dirs 下每个插件目录，创建 loader 并尝试加载
    void loadModules(const QStringList &dirs);
    bool loadFinished() const;

    SettingsPluginLoader *findLoader(const QString &module) const;
    // 有数据能力且已就绪的模块名
    QStringList readyModules() const;

Q_SIGNALS:
    // 某个 loader 的状态变化（转发自 SettingsPluginLoader）
    void loaderStateChanged(SettingsPluginLoader *loader);
    // 模块数据变化（转发自插件工厂的 propertiesChanged）
    void modulePropertiesChanged(const QString &module, const QVariantMap &properties);
    // 所有目录扫描与 loader 创建完成
    void loadAllFinished();
    // 某个模块首轮数据就绪
    void moduleDataReady(const QString &module);

private:
    void connectLoader(SettingsPluginLoader *loader);

private:
    QVector<SettingsPluginLoader *> m_loaders;
    bool m_loadFinished = false;
};

} // namespace dccSettings
