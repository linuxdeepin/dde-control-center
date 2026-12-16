cmake_minimum_required(VERSION 3.18)
set(BIN_NAME dde-security-question-helper)

set(SRCS
    main.cpp
    ime_utils.cpp
    dbus_service.cpp
    securityquestionverificationdialog.cpp
    passwordresetdialog.cpp
)

find_package(${QT_NS} COMPONENTS Widgets Gui DBus REQUIRED)
find_package(${DTK_NS} REQUIRED COMPONENTS Core Gui Widget)
pkg_check_modules(DEEPIN_PW_CHECK REQUIRED libdeepin_pw_check)
pkg_check_modules(LIBCRYPT REQUIRED libcrypt)

add_executable(${BIN_NAME}
    ${SRCS}
    ../plugin-accounts/operation/pwqualitymanager.cpp
)

target_include_directories(${BIN_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ../plugin-accounts/operation
)

target_link_libraries(${BIN_NAME} PRIVATE
    ${QT_NS}::Core
    ${QT_NS}::Gui
    ${QT_NS}::Widgets
    ${QT_NS}::DBus
    ${DTK_NS}::Core
    ${DTK_NS}::Gui
    ${DTK_NS}::Widget
    ${DEEPIN_PW_CHECK_LIBRARIES}
    ${LIBCRYPT_LIBRARIES}
)

install(TARGETS ${BIN_NAME} DESTINATION ${CMAKE_INSTALL_BINDIR})
