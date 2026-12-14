// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "settingsdatabroker.h"

#include "settingspluginloader.h"
#include "settingspluginmanager.h"

#include <QDBusConnection>
#include <QLoggingCategory>
#include <QTimer>

Q_LOGGING_CATEGORY(settingsBrokerLog, "org.deepin.dde.control-center.settings.broker")

namespace dccSettings {

SettingsDataBroker::SettingsDataBroker(SettingsPluginManager *plugins, QObject *parent)
    : QObject(parent)
    , m_plugins(plugins)
{
    // 后端终态变化时重派排队请求
    connect(m_plugins, &SettingsPluginManager::loaderStateChanged,
            this, &SettingsDataBroker::onLoaderStateChanged);
    // 加载完成后重派启动窗口内的请求
    connect(m_plugins, &SettingsPluginManager::loadAllFinished,
            this, &SettingsDataBroker::onLoadAllFinished);
    // 模块级变更转发为 DBus 信号
    connect(m_plugins, &SettingsPluginManager::modulePropertiesChanged,
            this, &SettingsDataBroker::modulePropertiesChanged);
    connect(m_plugins, &SettingsPluginManager::moduleDataReady,
            this, &SettingsDataBroker::onModuleDataReady);
}

SettingsDataBroker::~SettingsDataBroker()
{
    failAll(QStringLiteral("data service is shutting down"));
}

void SettingsDataBroker::setIdleTimer(QTimer *timer)
{
    m_idleTimer = timer;
}

QVariantMap SettingsDataBroker::get(const QString &module, const QVariantMap &param)
{
    return beginRequest(module, param, dccV25::DataOperation::Get);
}

QVariantMap SettingsDataBroker::set(const QString &module, const QVariantMap &param)
{
    return beginRequest(module, param, dccV25::DataOperation::Set);
}

QVariantMap SettingsDataBroker::beginRequest(const QString &module, const QVariantMap &param,
                                           dccV25::DataOperation op)
{
    const auto message = this->message();
    const auto connection = this->connection();
    setDelayedReply(true);

    const auto reject = [&connection, &message](const QString &name, const QString &text) {
        connection.send(message.createErrorReply(name, text));
        return QVariantMap();
    };

    if (param.size() > dccV25::DataRequest::kMaxParamKeys) {
        return reject(QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"),
                      QStringLiteral("request has too many keys"));
    }
    if (m_requests.size() >= dccV25::DataRequest::kMaxPendingTotal) {
        return reject(QStringLiteral("org.deepin.dde.ControlCenter.Settings1.Error.Busy"),
                      QStringLiteral("too many pending requests"));
    }
    const int outstanding = m_pending.value(module).size() + (m_running.contains(module) ? 1 : 0);
    if (outstanding >= dccV25::DataRequest::kMaxPendingPerModule) {
        return reject(QStringLiteral("org.deepin.dde.ControlCenter.Settings1.Error.Busy"),
                      QStringLiteral("too many pending requests for module: ") + module);
    }

    auto *request = new dccV25::DataRequest(m_nextId++, module, op, param,
                                            message.service(), QString(), connection, message, this);
    const quint64 id = request->id();
    QTimer::singleShot(dccV25::DataRequest::kTimeoutMs, this, [this, id] {
        auto it = m_requests.find(id);
        if (it == m_requests.end()) {
            return;
        }
        auto *expired = it.value();
        m_requests.erase(it);
        m_startupPending.removeAll(expired);
        const QString module = expired->module();
        auto pending = m_pending.find(module);
        if (pending != m_pending.end()) {
            pending->removeAll(expired);
            if (pending->isEmpty()) {
                m_pending.erase(pending);
                m_waitingReady.remove(module);
            }
        }
        expired->finishWithError(QStringLiteral("org.deepin.dde.ControlCenter.Settings1.Error.Timeout"),
                                 QStringLiteral("request timed out"));
        if (m_running.value(module) == id) {
            m_running.remove(module);
            dispatchNext(module);
        }
    });

    if (m_idleTimer) {
        m_idleTimer->start();
    }

    dispatch(request);
    return {};
}

void SettingsDataBroker::dispatch(dccV25::DataRequest *request)
{
    const QString module = request->module();
    SettingsPluginLoader *loader = m_plugins->findLoader(module);
    if (!loader) {
        if (!m_plugins->loadFinished()) {
            // loader 列表尚未建立：先挂起，加载完成后重新判定
            m_startupPending.append(request);
            m_requests.insert(request->id(), request);
            return;
        }
        complete(request, { dccV25::DataStatus::NotFound, {},
                            QStringLiteral("unknown module: ") + module }, false);
        return;
    }

    switch (loader->state()) {
    case SettingsPluginLoader::State::NotLoaded:
        // 尚未尝试加载：挂起，等 stateChanged
        m_pending[module].append(request);
        m_requests.insert(request->id(), request);
        return;
    case SettingsPluginLoader::State::Failed:
        complete(request, { dccV25::DataStatus::Failed, {},
                            QStringLiteral("backend failed to load") }, false);
        return;
    case SettingsPluginLoader::State::NotSupported:
        complete(request, { dccV25::DataStatus::NotSupported, {}, {} }, false);
        return;
    case SettingsPluginLoader::State::Ready:
        break;
    }

    const dccV25::DccCapability needed = request->operation() == dccV25::DataOperation::Get
            ? dccV25::DccCapability::Get
            : dccV25::DccCapability::Set;
    if (!loader->supportsCapability(needed)) {
        complete(request, { dccV25::DataStatus::NotSupported, {}, {} }, false);
        return;
    }

    if (m_running.contains(module)) {
        m_pending[module].append(request);
        m_requests.insert(request->id(), request);
        return;
    }
    m_running.insert(module, request->id());
    m_requests.insert(request->id(), request);

    const bool isGet = request->operation() == dccV25::DataOperation::Get;
    const quint64 requestId = request->id();
    const QVariantMap param = request->param();
    const QString caller = request->caller();
    // 延后到事件循环执行，不在 DBus 入口内做阻塞调用
    QMetaObject::invokeMethod(this, [this, requestId, module, param, caller, isGet] {
        execute(requestId, module, param, caller, isGet);
    }, Qt::QueuedConnection);
}

void SettingsDataBroker::execute(quint64 requestId, const QString &module, const QVariantMap &param,
                               const QString &caller, bool isGet)
{
    SettingsPluginLoader *loader = m_plugins->findLoader(module);
    dccV25::DccFactory_v20 *factory = loader ? loader->factory() : nullptr;
    if (!factory) {
        completeById(requestId, module, { dccV25::DataStatus::NotSupported, {}, {} });
        return;
    }
    const dccV25::DataReply reply = isGet ? factory->get(param, caller)
                                          : factory->set(param, caller);
    if (reply.status == dccV25::DataStatus::NotReady) {
        // 首轮数据未就绪：等待插件 dataReady 后重派
        auto *request = m_requests.value(requestId);
        if (!request) {
            completeById(requestId, module, reply);
            return;
        }
        m_running.remove(module);
        m_pending[module].append(request);
        m_waitingReady.insert(module);
        return;
    }
    qCDebug(settingsBrokerLog) << "reply" << module << int(reply.status);
    completeById(requestId, module, reply);
}

void SettingsDataBroker::completeById(quint64 requestId, const QString &module,
                                    const dccV25::DataReply &reply)
{
    const bool wasRunning = m_running.value(module) == requestId;
    if (wasRunning) {
        m_running.remove(module);
    }

    dccV25::DataRequest *request = m_requests.value(requestId);
    if (request) {
        complete(request, reply, wasRunning);
        return;
    }
    if (!wasRunning) {
        return;
    }
    auto queue = m_pending.find(module);
    if (queue != m_pending.end() && !queue->isEmpty()) {
        auto *next = queue->takeFirst();
        if (queue->isEmpty()) {
            m_pending.erase(queue);
        }
        if (next) {
            dispatch(next);
        }
    }
}

void SettingsDataBroker::complete(dccV25::DataRequest *request, const dccV25::DataReply &reply,
                               bool wasRunning)
{
    if (!request) {
        return;
    }
    const QString module = request->module();
    m_requests.remove(request->id());
    auto pending = m_pending.find(module);
    if (pending != m_pending.end()) {
        pending->removeAll(request);
        if (pending->isEmpty()) {
            m_pending.erase(pending);
        }
    }

    request->finishFromReply(reply);

    if (!wasRunning) {
        return;
    }
    auto queue = m_pending.find(module);
    if (queue != m_pending.end() && !queue->isEmpty()) {
        auto *next = queue->takeFirst();
        if (queue->isEmpty()) {
            m_pending.erase(queue);
        }
        if (next) {
            dispatch(next);
        }
    }
}

void SettingsDataBroker::onLoaderStateChanged(SettingsPluginLoader *loader)
{
    if (!loader) {
        return;
    }
    const auto pending = m_pending.take(loader->name());
    for (auto *request : pending) {
        if (request) {
            dispatch(request);
        }
    }
}

void SettingsDataBroker::onLoadAllFinished()
{
    const auto startup = m_startupPending;
    m_startupPending.clear();
    for (auto *request : startup) {
        if (request && m_requests.contains(request->id())) {
            dispatch(request);
        }
    }
}

void SettingsDataBroker::onModuleDataReady(const QString &module)
{
    m_waitingReady.remove(module);
    if (!m_running.contains(module)) {
        dispatchNext(module);
    }
}

void SettingsDataBroker::dispatchNext(const QString &module)
{
    auto queue = m_pending.find(module);
    if (queue == m_pending.end() || queue->isEmpty()) {
        return;
    }
    auto *next = queue->takeFirst();
    if (queue->isEmpty()) {
        m_pending.erase(queue);
    }
    if (next) {
        dispatch(next);
    }
}

void SettingsDataBroker::failAll(const QString &reason)
{
    const auto requests = m_requests;
    m_startupPending.clear();
    m_requests.clear();
    m_waitingReady.clear();
    m_pending.clear();
    for (auto *request : requests) {
        if (request) {
            request->finishWithError(QStringLiteral("org.deepin.dde.ControlCenter.Settings1.Error.Cancelled"),
                                     reason);
        }
    }
}

} // namespace dccSettings

#include "settingsdatabroker.moc"
