// SPDX-FileCopyrightText: 2024 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginexample.h"

#include "dccfactory.h"

PluginExample::PluginExample(QObject *parent)
    : QObject(parent)
    , m_calcType(0)
{
}

void PluginExample::initialized()
{
    // 早于 create() 调用，可在此注册 QML 类型等全局初始化
}

void PluginExample::active()
{
    // 后端对象已创建，可在此启动定时器、订阅外部变更等
}

void PluginExample::deactive()
{
    // 后端对象释放前调用，在此释放资源
}

dccV25::DataReply PluginExample::get(const QVariantMap &param, const QString &caller)
{
    Q_UNUSED(caller)

    // 所有数据模块的统一约定：param 含保留键 keys 时忽略其他键，返回支持的键表
    if (param.contains(QStringLiteral("keys"))) {
        return { dccV25::DataStatus::Ok,
                 { { QStringLiteral("keys"), QStringList { QStringLiteral("calcType") } } }, {} };
    }

    // 返回请求键的当前值；未请求任何键时返回全部支持的键
    QVariantMap value;
    if (param.isEmpty() || param.contains(QStringLiteral("calcType"))) {
        value.insert(QStringLiteral("calcType"), m_calcType);
    }
    return { dccV25::DataStatus::Ok, value, {} };
}

dccV25::DataReply PluginExample::set(const QVariantMap &param, const QString &caller)
{
    Q_UNUSED(caller)

    QVariantMap result;
    for (auto it = param.constBegin(); it != param.constEnd(); ++it) {
        if (it.key() != QStringLiteral("calcType")) {
            result.insert(it.key(), QStringLiteral("unsupported key"));
            continue;
        }
        bool ok = false;
        const int type = it.value().toInt(&ok);
        if (!ok || type < 0 || type > 3) {
            result.insert(it.key(), QStringLiteral("calcType must be an integer in [0, 3]"));
            continue;
        }
        setCalcType(type);
        // 空串表示该项已提交；非空串为该键的错误信息
        result.insert(it.key(), QString());
    }
    return { dccV25::DataStatus::Ok, result, {} };
}

QString PluginExample::name() const
{
    return m_name;
}

void PluginExample::setName(const QString &name)
{
    if (m_name != name) {
        m_name = name;
        Q_EMIT nameChanged(m_name);
    }
}

int PluginExample::calc(int a, int b)
{
    switch (m_calcType) {
    case 0: // +
        return a + b;
    case 1: // -
        return a - b;
    case 2: // *
        return a * b;
    case 3: // /
        return b == 0 ? 0 : a / b;
    default:
        return a + b;
    }
}

void PluginExample::setCalcType(int type)
{
    if (m_calcType != type) {
        m_calcType = type;
        Q_EMIT calcTypeChanged(m_calcType);
        Q_EMIT propertiesChanged({ { QStringLiteral("calcType"), QVariant(m_calcType) } });
    }
}

DCC_FULL_FACTORY_CLASS(PluginExample) // 声明全部能力
#include "pluginexample.moc"
