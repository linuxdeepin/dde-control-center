// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef DCCFACTORY_H
#define DCCFACTORY_H

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantMap>

namespace dccV25 {
#define DccFactory_iid "org.deepin.dde.dcc-factory/v2.0"
class DccObject;

// 数据通道结果。框架与插件用状态区分“未实现”“未就绪”和“成功”，
// 不能用空字符串同时表达这三种含义。
enum class DataStatus : quint8 {
    Ok = 0,
    NotSupported = 1,
    InvalidArgs = 2,
    NotReady = 3,
    AccessDenied = 4,
    Failed = 5,
    NotFound = 6, // 模块不存在：与参数错误、后端失败区分开
};

struct DataReply
{
    DataStatus status = DataStatus::NotSupported;
    // Get 返回请求键到结果的映射；Set 返回每项的逐项结果（空值表示成功）
    QVariantMap value;
    QString message;
};
// 插件能力位。由 DCC_FULL_FACTORY_CLASS 内联的 pluginmeta.json 声明（见文件末尾说明），
// 框架在 dlopen 后读取该文件的解析结果得到能力位；此类枚举仅用于在内存中表达解析结果，
// 不再有对应的虚函数。
enum class DccCapability : quint8 {
    None = 0,
    Get = 1 << 0,               // 数据通道：get()
    Set = 1 << 1,               // 数据通道：set()
    PropertiesChanged = 1 << 2, // 变更通知：propertiesChanged
    Lifecycle = 1 << 3,         // initialized/active/deactive 生命周期钩子
    DccObjectPage = 1 << 4,     // dccObject() 页面回退
};
Q_DECLARE_FLAGS(DccCapabilities, DccCapability)

class DccFactory_v20 : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    ~DccFactory_v20() override = default;

    // 在主线程中调用，保证早于 create()，可在此注册 qml 类型
    virtual void initialized() { }

    // 作为数据返回，会导出为 dccData 供 main.qml 使用，在子线程中调用
    // 返回的 QObject 顶层对象必须未设置跨线程 parent，由框架迁移到主线程后接管
    virtual QObject *create(QObject * = nullptr) { return nullptr; }

    // 激活，在主线程中调用，位于数据迁移到主线程之后
    virtual void active() { }

    // 停用，在主线程中调用，位于数据对象释放之前
    virtual void deactive() { }

    // 未提供 qml 的，可在此自己加载 qml 返回 DccObject 对象，在主线程中调用
    virtual DccObject *dccObject(QObject * = nullptr) { return nullptr; }

    // DBus 数据通道，在框架的数据工作线程中调用
    // param 为模块定义的键值映射
    // caller 为真实 DBus 调用者唯一总线名（如 ":1.42"），不接受请求体自称的身份
    // 无法解析时为空串——插件须把空串当作"未知"，不能用其它字段补齐后当真
    virtual DataReply get(const QVariantMap &, const QString &caller)
    {
        Q_UNUSED(caller)
        return {};
    }

    virtual DataReply set(const QVariantMap &, const QString &caller)
    {
        Q_UNUSED(caller)
        return {};
    }

Q_SIGNALS:
    // 模块中有设置项变化时发出，由框架转成带模块名的 DBus 信号
    void propertiesChanged(const QVariantMap &properties);
    // 首轮数据就绪：Broker 收到后重派等待中的请求
    void dataReady();
};
} // namespace dccV25
Q_DECLARE_OPERATORS_FOR_FLAGS(dccV25::DccCapabilities)
Q_DECLARE_INTERFACE(dccV25::DccFactory_v20, DccFactory_iid)

// ==== 插件元数据 pluginmeta.json ====
//
// 需要声明能力位的插件用 DCC_FULL_FACTORY_CLASS，在代码目录下提供 pluginmeta.json
// （固定文件名），由该宏通过 Q_PLUGIN_METADATA(... FILE "pluginmeta.json")
// 内联进 .so 的元数据段。
// DCC_FACTORY_CLASS 是兼容旧插件的接入方式：只实现 create()、不声明任何能力位，
// 不内联该文件，因此没有 pluginmeta.json 也能正常编译。
//
// 框架读取方式：
//   QPluginLoader loader(soPath);
//   const QJsonObject meta = loader.metaData().value("MetaData").toObject();
//   // metaData() 只解析元数据段，不 dlopen 插件代码——
//   // 数据进程据此在加载代码之前筛掉无数据能力的插件。
//
// 字段：
//   api           string    元数据协议版本，当前 "2.0.0"。
//   capabilities  string[]  能力位声明，取值见下表；未列出的能力视为不支持。
//
// capabilities 取值：
//   "lifecycle"          提供 initialized()/active()/deactive() 生命周期钩子。
//                        所有插件都应声明。
//   "get"                实现 get()，可响应 DBus Get。
//   "set"                实现 set()，可响应 DBus Set。
//   "propertiesChanged"  发出 propertiesChanged 信号，框架会转发为
//                        模块级 DBus PropertiesChanged。
//   "dccObjectPage"      通过 dccObject() 提供页面。
//
// 示例（有数据通道的插件）：
//   {
//       "api": "2.0.0",
//       "capabilities": [ "lifecycle", "get", "set", "propertiesChanged" ]
//   }
//
// 示例（仅 UI、无数据通道的插件）：
//   {
//       "api": "2.0.0",
//       "capabilities": [ "lifecycle" ]
//   }
//
// 注意：能力位的唯一事实来源就是这个文件。
// （声明了 get/set 但未实现，Get/Set 会走到基类默认实现并返回 NotSupported）。

// 基础接入（兼容旧插件）：每次 create() 新建后端对象。
// 不声明能力位，元数据段为空，设置进程不会把它当作数据模块。
#define DCC_FACTORY_CLASS(classname)                                          \
    namespace {                                                               \
    class Q_DECL_EXPORT classname##DccFactory : public dccV25::DccFactory_v20 \
    {                                                                         \
        Q_OBJECT                                                              \
        Q_PLUGIN_METADATA(IID DccFactory_iid)                                 \
        Q_INTERFACES(dccV25::DccFactory_v20)                                  \
    public:                                                                   \
        using dccV25::DccFactory_v20::DccFactory_v20;                         \
        QObject *create(QObject *parent = nullptr) override                   \
        {                                                                     \
            return new classname(parent);                                     \
        }                                                                     \
    };                                                                        \
    }

// 完整接入：缓存后端对象并转发 initialized/active/deactive/get/set 及变更信号。
// 声明全部能力；后端是否真的实现由模块自身保证。
// 后端需要提供 static void initialized()、active()、deactive()、get()、set()
// 以及 propertiesChanged(const QVariantMap &) 信号
#define DCC_FULL_FACTORY_CLASS(classname)                                                                                                                                          \
    namespace {                                                                                                                                                                    \
    class Q_DECL_EXPORT classname##DccFactory : public dccV25::DccFactory_v20                                                                                                      \
    {                                                                                                                                                                              \
        Q_OBJECT                                                                                                                                                                   \
        Q_PLUGIN_METADATA(IID DccFactory_iid FILE "pluginmeta.json")                                                                                                               \
        Q_INTERFACES(dccV25::DccFactory_v20)                                                                                                                                       \
    public:                                                                                                                                                                        \
        using dccV25::DccFactory_v20::DccFactory_v20;                                                                                                                              \
        void initialized() override                                                                                                                                                \
        {                                                                                                                                                                          \
            classname::initialized();                                                                                                                                              \
        }                                                                                                                                                                          \
        QObject *create(QObject *parent = nullptr) override                                                                                                                        \
        {                                                                                                                                                                          \
            if (m_object) {                                                                                                                                                        \
                return m_object;                                                                                                                                                   \
            }                                                                                                                                                                      \
            m_object = new classname(parent);                                                                                                                                      \
            connect(m_object, &classname::propertiesChanged, this, &classname##DccFactory::propertiesChanged);                                                                     \
            connect(m_object, &classname::dataReady, this, &classname##DccFactory::dataReady);                                                                                       \
            return m_object;                                                                                                                                                       \
        }                                                                                                                                                                          \
        void active() override                                                                                                                                                     \
        {                                                                                                                                                                          \
            if (m_object) {                                                                                                                                                        \
                m_object->active();                                                                                                                                                \
            }                                                                                                                                                                      \
        }                                                                                                                                                                          \
        void deactive() override                                                                                                                                                   \
        {                                                                                                                                                                          \
            if (m_object) {                                                                                                                                                        \
                m_object->deactive();                                                                                                                                              \
            }                                                                                                                                                                      \
        }                                                                                                                                                                          \
        dccV25::DataReply get(const QVariantMap &param, const QString &caller) override                                                                                            \
        {                                                                                                                                                                          \
            if (!m_object) {                                                                                                                                                       \
                return { dccV25::DataStatus::NotReady, {}, QStringLiteral("backend not created") };                                                                                \
            }                                                                                                                                                                      \
            return m_object->get(param, caller);                                                                                                                                   \
        }                                                                                                                                                                          \
        dccV25::DataReply set(const QVariantMap &param, const QString &caller) override                                                                                            \
        {                                                                                                                                                                          \
            if (!m_object) {                                                                                                                                                       \
                return { dccV25::DataStatus::NotReady, {}, QStringLiteral("backend not created") };                                                                                \
            }                                                                                                                                                                      \
            return m_object->set(param, caller);                                                                                                                                   \
        }                                                                                                                                                                          \
    private:                                                                                                                                                                       \
        QPointer<classname> m_object;                                                                                                                                              \
    };                                                                                                                                                                             \
    }
#endif // DCCFACTORY_H
