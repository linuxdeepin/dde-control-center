// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "dccfactory.h"

#include <QObject>
#include <QQmlEngine>
#include <QString>

namespace dccV25 {

class DccObject;

class DccPluginManager;

class DccPluginLoader : public QObject
{
    Q_OBJECT

public:
    // Status bit flags for state machine
    enum Status {
        // metaData 0xFF000000
        PluginBegin = 0x10000000,
        PluginEnd = 0x20000000,
        MetaDataLoad = 0x02000000,
        MetaDataEnd = 0x04000000,
        MetaDataErr = 0x08000000,
        // module 0x00FF0000
        ModuleLoad = 0x00010000,
        ModuleCreate = 0x00020000,
        ModuleEnd = 0x00400000,
        ModuleErr = 0x00800000,
        // data 0x0000FF00
        DataBegin = 0x00000100,
        DataLoad = 0x00000200,
        DataEnd = 0x00004000,
        DataErr = 0x00008000,
        // mainObj 0x000000FF
        MainObjLoad = 0x00000001,
        MainObjCreate = 0x00000002,
        MainObjAdd = 0x00000004,
        MainObjEnd = 0x00000040,
        MainObjErr = 0x00000080,

        PluginErrMask = MetaDataErr | ModuleErr | DataErr | MainObjErr,
        PluginEndMask = PluginEnd | MetaDataEnd | ModuleEnd | DataEnd | MainObjEnd,
    };
    Q_DECLARE_FLAGS(StatusFlags, Status)
    Q_FLAG(StatusFlags)

    // Plugin version and capabilities
    enum Type {
        T_Unknown = 0,
        T_V1_0 = 0x01000000,
        T_V1_1 = 0x02000000,
        T_V_MASK = 0xFF000000,

        T_HasModule = 0x00000001,
        T_HasMain = 0x00000002,
        T_DataMask = 0x00000003,
        T_ShortMain = 0x00000004, // main module named main.qml
        T_NoDataSo = 0x00000008,  // 目录中不存在 {name}.so：纯 QML 插件，无 C++ 数据后端
    };
    Q_DECLARE_FLAGS(TypeFlags, Type)
    Q_FLAG(TypeFlags)

    explicit DccPluginLoader(const QString &name, const QString &path, DccPluginManager *manager);
    ~DccPluginLoader() override;

    // Properties
    inline QString name() const { return objectName(); };

    QString path() const;
    StatusFlags status() const;
    TypeFlags type() const;
    DccObject *module() const;
    DccObject *mainObj() const;
    DccObject *soObj() const;
    QObject *data() const;
    // 插件 pluginmeta.json 声明的能力位（loadData 时读取）。
    // 这是能力的唯一事实来源。
    DccCapabilities declaredCapabilities() const { return m_declaredCapabilities; }
    void setLog(const QString &log);
    // 是否有 C++ 数据后端：加载时按是否存在 {name}.so 记录在类型位中
    bool hasDataBackend() const { return !(m_type & T_NoDataSo); }
    bool isFinished() const;
    bool isVisibleToApp() const;

    // Dependency injection
    void setType(TypeFlags type);

    // Loading methods
    bool loadMetaData();
    bool loadModule();
    // loadData 在工作线程加载动态库并分派接口版本；
    // 返回 true 表示 v2 插件已将 factory 迁移到主线程，需等 initialized() 后再 createData
    bool loadData();
    void initializeFactory();  // 主线程：调用 v2 initialized()，只执行一次
    void createData();
    void createDccObject();
    void moveThread();
    void updateParent();
    void loadMain();
    void addMainObject();
    void activate();   // 主线程：调用 v2 active()。实例生命周期内只执行一次，
                       // 隐藏后重载也不会再次调用（见 updateVisible 的说明）
    void deactivate(); // 主线程：调用 v2 deactive()，与 activate 成对、只执行一次

    // Utility
    uint version() const;
    void transitionStatus(StatusFlags status);
private:
    // Private helper methods
    bool updateType();

public Q_SLOTS:
    void updateVisible(bool visibleToApp);

Q_SIGNALS:
    void statusChanged(DccPluginLoader *loader, StatusFlags status);
    // v2 插件在工作线程完成动态库加载并把 factory 迁移到主线程后发出
    void factoryReady(DccPluginLoader *loader);

private:
    QString m_path;
    std::atomic<StatusFlags> m_status;
    TypeFlags m_type;

    // v2 为原生工厂（插件库所有，loader 只借用）；v1 为 DccFactoryV1Adapter，
    // 由 loader 独占创建并负责释放。两类所有权必须显式区分，不能靠是否为 nullptr 推断。
    DccFactory_v20 *m_factory;
    bool m_ownsFactory = false;
    // pluginmeta.json 声明的能力位（dlopen 前读取）
    DccCapabilities m_declaredCapabilities;
    DccObject *m_module;
    DccObject *m_mainObj;
    DccObject *m_soObj;
    QObject *m_data;

    // v2 生命周期阶段：initialized 在工作线程读取（loadData 分派 v1/v2）
    // 并在 v1 分支写入；其余只在主线程修改。
    std::atomic<bool> m_initialized{ false };
    bool m_activated = false;
    bool m_deactivated = false;

    DccPluginManager *m_pManager;
    QStringList m_log;
};

} // namespace dccV25

Q_DECLARE_METATYPE(dccV25::DccPluginLoader *)
Q_DECLARE_OPERATORS_FOR_FLAGS(dccV25::DccPluginLoader::StatusFlags)
Q_DECLARE_OPERATORS_FOR_FLAGS(dccV25::DccPluginLoader::TypeFlags)
