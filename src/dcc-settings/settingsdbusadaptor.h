// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 数据进程的 DBus 接口：只暴露数据通道（Get/Set/PropertiesChanged）。
#pragma once

#include <QDBusAbstractAdaptor>
#include <QString>
#include <QVariantMap>

namespace dccSettings {

class SettingsDataBroker;

class SettingsDBusAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.deepin.dde.ControlCenter.Settings1")
    // 显式声明对外接口：改动槽/信号时必须同步维护这里。
    Q_CLASSINFO("D-Bus Introspection",
                "<interface name=\"org.deepin.dde.ControlCenter.Settings1\">\n"
                "  <method name=\"Get\">\n"
                "    <arg name=\"module\" type=\"s\" direction=\"in\"/>\n"
                "    <arg name=\"param\" type=\"a{sv}\" direction=\"in\"/>\n"
                "    <arg name=\"value\" type=\"a{sv}\" direction=\"out\"/>\n"
                "  </method>\n"
                "  <method name=\"Set\">\n"
                "    <arg name=\"module\" type=\"s\" direction=\"in\"/>\n"
                "    <arg name=\"param\" type=\"a{sv}\" direction=\"in\"/>\n"
                "    <arg name=\"result\" type=\"a{sv}\" direction=\"out\"/>\n"
                "  </method>\n"
                "  <signal name=\"PropertiesChanged\">\n"
                "    <arg name=\"module\" type=\"s\" direction=\"out\"/>\n"
                "    <arg name=\"properties\" type=\"a{sv}\" direction=\"out\"/>\n"
                "  </signal>\n"
                "</interface>\n")

public:
    explicit SettingsDBusAdaptor(SettingsDataBroker *parent);

public Q_SLOTS:
    // 返回请求键到值的映射；键为 "keys" 时返回模块支持的键表
    QVariantMap Get(const QString &module, const QVariantMap &param);
    // 返回每个请求键的逐项结果：空值表示已提交，非空为错误信息
    QVariantMap Set(const QString &module, const QVariantMap &param);

Q_SIGNALS:
    void PropertiesChanged(const QString &module, const QVariantMap &properties);
};

} // namespace dccSettings
