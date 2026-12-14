# SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: GPL-3.0-or-later
#
# 数据进程：只提供 DBus 数据通道，独立实现，不链接界面进程代码。

set(Settings_Name dde-control-center-settings)

add_executable(${Settings_Name}
    main.cpp
    settingsdbusadaptor.cpp
    settingsdbusadaptor.h
    settingsdatabroker.cpp
    settingsdatabroker.h
    settingspluginloader.cpp
    settingspluginloader.h
    settingspluginmanager.cpp
    settingspluginmanager.h
    dccdatarequest.cpp
    dccdatarequest.h
    # security loader 握手：与界面进程同一实现（只依赖 Qt/DBus）
    ${DCC_PROJECT_ROOT_DIR}/src/dde-control-center/securityloaderhelper.cpp
    ${DCC_PROJECT_ROOT_DIR}/src/dde-control-center/securityloaderhelper.h
)

target_compile_definitions(${Settings_Name} PRIVATE CVERSION="${CMAKE_PROJECT_VERSION}")

target_include_directories(${Settings_Name} PRIVATE
    ${DCC_PROJECT_ROOT_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../dde-control-center
)

target_link_libraries(${Settings_Name} PRIVATE
    ${DCC_FRAME_Library}
    ${DTK_NS}::Core
    ${DTK_NS}::Gui
    ${QT_NS}::Core
    ${QT_NS}::Gui
    ${QT_NS}::DBus
    # 插件 .so 内部调用 qmlRegisterType 等符号；数据进程不建 QML 引擎，
    # 但仍需链接 Qml 以满足动态链接期的符号解析。
    ${QT_NS}::Qml
)

# 插件 .so 在 dlopen 时会引用 Qml 符号；数据进程自身不直接用 Qml，
# --as-needed 会把 libQt6Qml 丢掉，导致插件加载失败。显式保留。
target_link_options(${Settings_Name} PRIVATE "-Wl,--no-as-needed")


# 数据进程经 security loader 启动（与界面进程一致）
install(TARGETS ${Settings_Name} DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/deepin)
install(PROGRAMS "${DCC_PROJECT_ROOT_DIR}/misc/dde-control-center-settings-loader-wrapper"
    DESTINATION ${CMAKE_INSTALL_BINDIR}
    RENAME dde-control-center-settings
    PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

configure_file(
    ${DCC_PROJECT_ROOT_DIR}/misc/org.deepin.dde.ControlCenter.Settings1.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/org.deepin.dde.ControlCenter.Settings1.service
    @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.deepin.dde.ControlCenter.Settings1.service
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/dbus-1/services)

if (NOT DEFINED SYSTEMD_USER_UNIT_DIR)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(Systemd REQUIRED systemd)
    pkg_get_variable(SYSTEMD_USER_UNIT_DIR systemd systemduserunitdir)
endif()

configure_file(
    ${DCC_PROJECT_ROOT_DIR}/misc/systemd/dde-control-center-settings.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/org.deepin.dde.control-center-settings.service
    @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.deepin.dde.control-center-settings.service
        DESTINATION ${SYSTEMD_USER_UNIT_DIR})
