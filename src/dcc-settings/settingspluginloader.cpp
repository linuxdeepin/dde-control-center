// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "settingspluginloader.h"
#include "settingspluginmanager.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPluginLoader>

Q_LOGGING_CATEGORY(settingsPluginLog, "org.deepin.dde.control-center.settings.plugin")

namespace dccSettings {

namespace {

// 元数据字符串 -> 能力位。未知字符串忽略并告警。
dccV25::DccCapabilities capabilitiesFromMeta(const QJsonObject &metaData)
{
    static const QHash<QString, dccV25::DccCapability> map = {
        { QStringLiteral("lifecycle"), dccV25::DccCapability::Lifecycle },
        { QStringLiteral("get"), dccV25::DccCapability::Get },
        { QStringLiteral("set"), dccV25::DccCapability::Set },
        { QStringLiteral("propertiesChanged"), dccV25::DccCapability::PropertiesChanged },
        { QStringLiteral("dccObjectPage"), dccV25::DccCapability::DccObjectPage },
    };

    dccV25::DccCapabilities caps;
    const QJsonArray declared = metaData.value(QStringLiteral("capabilities")).toArray();
    for (const auto &value : declared) {
        const QString name = value.toString();
        const auto it = map.constFind(name);
        if (it == map.constEnd()) {
            qCWarning(settingsPluginLog) << "unknown capability:" << name;
            continue;
        }
        caps |= it.value();
    }
    return caps;
}

} // namespace

SettingsPluginLoader::SettingsPluginLoader(const QString &name, const QString &path, QObject *parent)
    : QObject(parent)
    , m_name(name)
    , m_path(path)
{
}

SettingsPluginLoader::~SettingsPluginLoader()
{
    unloadBackend();
}

bool SettingsPluginLoader::supportsCapability(dccV25::DccCapability capability) const
{
    // 能力位来自 pluginmeta.json（唯一事实来源）
    return m_factory && m_declaredCapabilities.testFlag(capability);
}

bool SettingsPluginLoader::readMetadata()
{
    const QString soPath = m_path + "/" + m_name + ".so";
    if (!QFile::exists(soPath)) {
        m_error = QStringLiteral("no .so");
        return false;
    }

    // metaData() 只解析 .so 内置的 CBOR 元数据段，不 dlopen
    QPluginLoader probe(soPath);
    const QJsonObject meta = probe.metaData();
    const QString iid = meta.value(QStringLiteral("IID")).toString();
    if (iid != QString::fromLatin1(qobject_interface_iid<dccV25::DccFactory_v20 *>())) {
        m_error = QStringLiteral("iid not v2: ") + iid;
        return false;
    }
    m_declaredCapabilities =
            capabilitiesFromMeta(meta.value(QStringLiteral("MetaData")).toObject());
    return true;
}

bool SettingsPluginLoader::loadLibrary()
{
    const QString soPath = m_path + "/" + m_name + ".so";
    QPluginLoader loader(soPath);
    if (!loader.load()) {
        m_error = loader.errorString();
        return false;
    }
    QObject *instance = loader.instance();
    auto *factory = qobject_cast<dccV25::DccFactory_v20 *>(instance);
    if (!factory) {
        m_error = QStringLiteral("cast to v2 factory failed");
        loader.unload();
        return false;
    }
    m_factory = factory;
    // 插件库持有 factory，loader 只借用；不主动 unload 以免工厂悬空
    m_ownsFactory = false;
    return true;
}

void SettingsPluginLoader::load()
{
    if (m_state != State::NotLoaded) {
        return;
    }

    // 1) 元数据阶段：无 Get/Set 能力直接判定 NotSupported，不 dlopen
    if (!readMetadata()) {
        qCInfo(settingsPluginLog) << m_name << "skipped:" << m_error;
        m_state = State::NotSupported;
        Q_EMIT stateChanged(this);
        return;
    }
    if (!m_declaredCapabilities.testFlag(dccV25::DccCapability::Get)
            && !m_declaredCapabilities.testFlag(dccV25::DccCapability::Set)) {
        qCInfo(settingsPluginLog) << m_name << "skipped: no data capability in metadata";
        m_state = State::NotSupported;
        Q_EMIT stateChanged(this);
        return;
    }

    // 插件的独立翻译可选，须在加载库和调用工厂之前安装。
    SettingsPluginManager::installTranslator(m_name, true);

    // 2) dlopen 并取得工厂
    if (!loadLibrary()) {
        qCWarning(settingsPluginLog) << m_name << "load failed:" << m_error;
        m_state = State::Failed;
        Q_EMIT stateChanged(this);
        return;
    }

    // 3) 生命周期：initialized → create → active
    m_factory->initialized();
    if (!m_factory->create()) {
        qCWarning(settingsPluginLog) << m_name << "create() returned null";
        m_state = State::Failed;
        Q_EMIT stateChanged(this);
        return;
    }
    if (supportsCapability(dccV25::DccCapability::PropertiesChanged)) {
        connect(m_factory, &dccV25::DccFactory_v20::propertiesChanged,
                this, &SettingsPluginLoader::propertiesChanged);
    }
    connect(m_factory, &dccV25::DccFactory_v20::dataReady,
            this, &SettingsPluginLoader::dataReady);
    m_factory->active();

    m_state = State::Ready;
    qCInfo(settingsPluginLog) << m_name << "ready";
    Q_EMIT stateChanged(this);
}

void SettingsPluginLoader::unloadBackend()
{
    if (m_factory) {
        disconnect(m_factory, &dccV25::DccFactory_v20::propertiesChanged,
                   this, &SettingsPluginLoader::propertiesChanged);
        m_factory->deactive();
        m_factory = nullptr;
    }
    if (m_ownsFactory) {
        m_ownsFactory = false;
    }
    m_state = State::NotLoaded;
}

} // namespace dccSettings

#include "settingspluginloader.moc"
