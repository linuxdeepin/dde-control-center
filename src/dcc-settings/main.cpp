// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 数据进程入口：只提供 DBus 数据通道，无窗口、无 QML 引擎。
#include "settingsdatabroker.h"
#include "settingsdbusadaptor.h"
#include "settingspluginmanager.h"
#include "securityloaderhelper.h"

#include <DLog>

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QDBusConnection>
#include <QTimer>

DCORE_USE_NAMESPACE

namespace {

const QString SettingsService = QStringLiteral("org.deepin.dde.ControlCenter.Settings1");
const QString SettingsPath = QStringLiteral("/org/deepin/dde/ControlCenter/Settings1");

QStringList defaultPluginPaths()
{
    const QString pluginsDir(DefaultModuleDirectory);
    return { pluginsDir + "/plugins_v1.1", pluginsDir + "/plugins_v1.0" };
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("deepin");
    app.setApplicationName("dde-control-center-settings");
#ifdef CVERSION
    app.setApplicationVersion(QString(CVERSION));
#else
    app.setApplicationVersion("6.2");
#endif

    DLogManager::setLogFormat(
            "%{time}{yy-MM-ddTHH:mm:ss.zzz} [%{type}] [%{category}] <%{function}:%{line}> %{message}");
    DLogManager::registerJournalAppender();
    DLogManager::registerConsoleAppender();

    // 内置插件和程序文案复用已安装的主程序翻译。
    dccSettings::SettingsPluginManager::installTranslator(QStringLiteral("dde-control-center"));

    // 由 security loader 注入的握手 fd；缺失时视为直接启动
    QCommandLineOption fd1Opt("fd1", "fd1 from security loader", "fd1");
    QCommandLineOption fd2Opt("fd2", "fd2 from security loader", "fd2");
    QCommandLineOption specOption("spec", "load plugins from specialdir", "plugindir");
    QCommandLineOption idleOption("idle-timeout", "exit after N seconds without requests", "seconds",
                                  "30");
    QCommandLineParser parser;
    parser.setApplicationDescription(
            QCoreApplication::translate("DccSettings", "DDE Control Center Settings Service"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption(fd1Opt);
    parser.addOption(fd2Opt);
    parser.addOption(specOption);
    parser.addOption(idleOption);
    parser.process(app);

    // security loader 握手：loader 注入 fd1/fd2 时必须先完成握手，
    // 否则 loader 侧等待超时会终止本进程（表现为 D-Bus 激活失败）。
    int fd1 = -1, fd2 = -1;
    if (parser.isSet(fd1Opt))
        fd1 = parser.value(fd1Opt).toInt();
    if (parser.isSet(fd2Opt))
        fd2 = parser.value(fd2Opt).toInt();
    SecurityLoaderHelper::instance().doSecurityLoader(fd1, fd2);

    QDBusConnection connection = QDBusConnection::sessionBus();
    if (!connection.registerService(SettingsService)) {
        qWarning() << "settings dbus service already registered, pid:" << app.applicationPid();
        return -1;
    }

    const QStringList dirs = parser.isSet(specOption) ? parser.values(specOption)
                                                      : defaultPluginPaths();

    auto *plugins = new dccSettings::SettingsPluginManager(&app);
    auto *broker = new dccSettings::SettingsDataBroker(plugins, &app);
    auto *adaptor = new dccSettings::SettingsDBusAdaptor(broker);
    Q_UNUSED(adaptor)
    if (!connection.registerObject(SettingsPath, broker)) {
        qWarning() << "settings dbus object already registered, pid:" << app.applicationPid();
        connection.unregisterService(SettingsService);
        return -1;
    }

    // 对象先注册；加载放到事件循环内，加载期间的请求走排队路径
    QTimer::singleShot(0, plugins, [plugins, dirs]() {
        plugins->loadModules(dirs);
    });

    // 空闲退出：无请求超时后结束，由 D-Bus 再次激活拉起
    const int idleSeconds = qMax(1, parser.value(idleOption).toInt());
    auto *idleTimer = new QTimer(&app);
    idleTimer->setSingleShot(true);
    idleTimer->setInterval(idleSeconds * 1000);
    QObject::connect(idleTimer, &QTimer::timeout, &app, &QCoreApplication::quit);
    // 每次有请求进来，broker 会重置该计时器
    broker->setIdleTimer(idleTimer);
    idleTimer->start();

    return app.exec();
}
