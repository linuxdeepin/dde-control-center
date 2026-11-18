// SPDX-FileCopyrightText: 2024 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef PLUGINEXAMPLE_H
#define PLUGINEXAMPLE_H

#include "dccfactory.h"

#include <QObject>
#include <QVariantMap>

class PluginExample : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged FINAL)
public:
    explicit PluginExample(QObject *parent = nullptr);

    // 生命周期钩子：initialized 在 create() 之前调用，active/deactive 在
    // 后端对象创建后、释放前调用，均在主线程执行。
    static void initialized();
    void active();
    void deactive();

    // 数据接口：外部应用通过控制中心的 D-Bus 服务读写模块数据，
    // 插件只处理 param 和 caller，不直接接触 D-Bus。
    dccV25::DataReply get(const QVariantMap &param, const QString &caller);
    dccV25::DataReply set(const QVariantMap &param, const QString &caller);

    QString name() const;
    void setName(const QString &name);

    Q_INVOKABLE int calc(int a, int b);

public Q_SLOTS:
    void setCalcType(int type);

Q_SIGNALS:
    void nameChanged(const QString &name);
    void calcTypeChanged(int calcType);
    // 声明 propertiesChanged 能力后，框架会把它转发为模块级变更通知
    void propertiesChanged(const QVariantMap &properties);

private:
    QString m_name;
    int m_calcType;
};

#endif // PLUGINEXAMPLE_H
