// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 数据进程的请求层：准入检查、超时、同模块串行、按 id 恰好回复一次。
// 与界面进程的请求层语义一致，但只依赖本进程的 SettingsPluginManager。
#pragma once

#include "dccdatarequest.h"

#include <QDBusContext>

#include <QObject>

QT_BEGIN_NAMESPACE
class QTimer;
QT_END_NAMESPACE
#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <QVector>
#include <QSet>

namespace dccSettings {

class SettingsPluginLoader;
class SettingsPluginManager;

class SettingsDataBroker : public QObject, protected QDBusContext
{
    Q_OBJECT
public:
    explicit SettingsDataBroker(SettingsPluginManager *plugins, QObject *parent = nullptr);
    ~SettingsDataBroker() override;

    // DBus 入口（由 adaptor 调用）
    QVariantMap get(const QString &module, const QVariantMap &param);
    QVariantMap set(const QString &module, const QVariantMap &param);


    // 空闲计时：每次请求进来时重置，由 main 创建并注入
    void setIdleTimer(QTimer *timer);

Q_SIGNALS:
    void modulePropertiesChanged(const QString &module, const QVariantMap &properties);

private:
    QVariantMap beginRequest(const QString &module, const QVariantMap &param,
                             dccV25::DataOperation op);
    void dispatch(dccV25::DataRequest *request);
    void execute(quint64 requestId, const QString &module, const QVariantMap &param,
                 const QString &caller, bool isGet);
    void completeById(quint64 requestId, const QString &module, const dccV25::DataReply &reply);
    void complete(dccV25::DataRequest *request, const dccV25::DataReply &reply, bool wasRunning);
    void failAll(const QString &reason);
    void onLoaderStateChanged(SettingsPluginLoader *loader);
    void onLoadAllFinished();
    void onModuleDataReady(const QString &module);
    void dispatchNext(const QString &module);

private:
    SettingsPluginManager *m_plugins;
    QHash<quint64, dccV25::DataRequest *> m_requests;
    QHash<QString, QVector<dccV25::DataRequest *>> m_pending;
    QHash<QString, quint64> m_running;
    quint64 m_nextId = 1;
    QVector<dccV25::DataRequest *> m_startupPending;
    QSet<QString> m_waitingReady;
    QTimer *m_idleTimer = nullptr;
};

} // namespace dccSettings
