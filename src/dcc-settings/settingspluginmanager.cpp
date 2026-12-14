// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "settingspluginmanager.h"

#include "settingspluginloader.h"

#include <DGuiApplicationHelper>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QLoggingCategory>
#include <utility>

Q_LOGGING_CATEGORY(settingsManagerLog, "org.deepin.dde.control-center.settings.manager")

namespace dccSettings {

SettingsPluginManager::SettingsPluginManager(QObject *parent)
    : QObject(parent)
{
}

SettingsPluginManager::~SettingsPluginManager()
{
    qDeleteAll(m_loaders);
    m_loaders.clear();
}

bool SettingsPluginManager::installTranslator(const QString &name, bool optional)
{
    const QStringList translateDirs = { TRANSLATE_READ_DIR,
                                        TRANSLATE_READ_DIR "/../v1.0", // 兼容旧版位置
                                        TRANSLATE_READ_DIR "/.." };

           // 插件翻译可选：内置插件（system/device/accounts 等）通常无独立 .qm，复用主程序翻译，
           // 此时直接跳过，避免触发 dtkgui "can not find qm files" 告警；
           // 第三方/新增插件若提供了独立 .qm 仍会正常加载。
           // 预检目录须与 DGuiApplicationHelper::loadTranslator 实际搜索路径保持一致：
           // 除此处传入的三个目录外，loadTranslator 还会追加 applicationDirPath/translations
           // 与 currentPath/translations。
    if (optional) {
        QStringList searchDirs = translateDirs;
        searchDirs << QDir(qApp->applicationDirPath()).absoluteFilePath("translations");
        searchDirs << QDir::current().absoluteFilePath("translations");

        bool hasQm = false;
        for (const QString &dir : std::as_const(searchDirs)) {
            if (!QDir(dir).entryList({ name + "_*.qm" }, QDir::Files).isEmpty()) {
                hasQm = true;
                break;
            }
        }
        if (!hasQm)
            return false;
    }

    return Dtk::Gui::DGuiApplicationHelper::loadTranslator(name, translateDirs, { QLocale() });
}

void SettingsPluginManager::connectLoader(SettingsPluginLoader *loader)
{
    connect(loader, &SettingsPluginLoader::stateChanged,
            this, &SettingsPluginManager::loaderStateChanged);
    connect(loader, &SettingsPluginLoader::propertiesChanged,
            this, [this, loader](const QVariantMap &properties) {
        Q_EMIT modulePropertiesChanged(loader->name(), properties);
    });
    connect(loader, &SettingsPluginLoader::dataReady, this, [this, loader]() {
        Q_EMIT moduleDataReady(loader->name());
    });
}

void SettingsPluginManager::loadModules(const QStringList &dirs)
{
    for (const QString &dir : dirs) {
        QDir pluginDir(dir);
        if (!pluginDir.exists()) {
            continue;
        }
        // dir 有两种形态：
        //   1) 插件目录本身（含 {name}.so）——--spec 单插件调试时使用
        //   2) 插件根目录（其下每个子目录是一个插件）——默认的 plugins_v1.1
        const QFileInfo self(pluginDir.absolutePath());
        if (pluginDir.exists(self.absoluteFilePath() + "/" + self.baseName() + ".so")) {
            auto *loader = new SettingsPluginLoader(self.baseName(), self.absoluteFilePath(), this);
            connectLoader(loader);
            m_loaders.append(loader);
            continue;
        }
        const auto entries = pluginDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &entry : entries) {
            // 绝对路径：--spec 可能是相对路径，加载器拼接 .so 路径时不能受工作目录影响
            auto *loader = new SettingsPluginLoader(entry.baseName(),
                                                  entry.absoluteFilePath(), this);
            connectLoader(loader);
            m_loaders.append(loader);
        }
    }

    // 同步加载：数据进程规模小（实际只有少数插件有数据能力），无需线程池。
    // 无数据能力的插件在 readMetadata() 阶段即返回，不会 dlopen。
    for (auto *loader : m_loaders) {
        loader->load();
    }

    m_loadFinished = true;
    Q_EMIT loadAllFinished();
    qCInfo(settingsManagerLog) << "loaded" << m_loaders.size() << "plugin(s), ready:"
                             << readyModules().join(QLatin1Char(','));
}

bool SettingsPluginManager::loadFinished() const
{
    return m_loadFinished;
}

SettingsPluginLoader *SettingsPluginManager::findLoader(const QString &module) const
{
    for (auto *loader : m_loaders) {
        if (loader->name() == module) {
            return loader;
        }
    }
    return nullptr;
}

QStringList SettingsPluginManager::readyModules() const
{
    QStringList ready;
    for (auto *loader : m_loaders) {
        if (loader->state() == SettingsPluginLoader::State::Ready) {
            ready.append(loader->name());
        }
    }
    return ready;
}

} // namespace dccSettings

#include "settingspluginmanager.moc"
