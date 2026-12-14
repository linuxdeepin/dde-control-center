cmake_minimum_required(VERSION 3.18)

set(PLUGIN_NAME dock)

file(GLOB_RECURSE Dock_Plugin_SRCS
    "operation/*.cpp"
    "operation/*.hpp"
    "operation/*.h"
    "res/dcc-dock-plugin.qrc" 
)

add_library(${PLUGIN_NAME} MODULE
    ${Dock_Plugin_SRCS}
)

target_include_directories(${PLUGIN_NAME} PRIVATE
    $<TARGET_PROPERTY:display-wayland-client,BINARY_DIR>
)

target_link_libraries(${PLUGIN_NAME} PRIVATE
    ${DCC_FRAME_Library}
    ${DTK_NS}::Gui
    display-wayland-client
)

dcc_install_plugin(NAME ${PLUGIN_NAME} TARGET ${PLUGIN_NAME})

if(UNITTEST)
    add_subdirectory(tests)
endif()
