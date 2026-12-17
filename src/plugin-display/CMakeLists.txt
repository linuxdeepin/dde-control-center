cmake_minimum_required(VERSION 3.18)

find_package(${QT_NS} REQUIRED COMPONENTS WaylandClient Concurrent)
find_package(PkgConfig REQUIRED)
find_package(TreelandProtocols 0.8 REQUIRED)
pkg_check_modules(WaylandClient REQUIRED IMPORTED_TARGET wayland-client)
pkg_check_modules(WLR_PROTOCOLS REQUIRED wlr-protocols)

execute_process(
    COMMAND pkg-config --variable=pkgdatadir wlr-protocols
    OUTPUT_VARIABLE WLR_PROTOCOLS_XML_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

file(GLOB_RECURSE WAYLAND_CLIENT_SRCS
    "wayland/client/*.cpp"
    "wayland/client/*.h"
)

add_library(display-wayland-client SHARED
    ${WAYLAND_CLIENT_SRCS}
)

qt_generate_wayland_protocol_client_sources(display-wayland-client
    FILES
        ${WLR_PROTOCOLS_XML_DIR}/unstable/wlr-output-management-unstable-v1.xml
        ${TREELAND_PROTOCOLS_DATA_DIR}/treeland-output-manager-unstable-v2.xml
        ${TREELAND_PROTOCOLS_DATA_DIR}/treeland-output-uuid-unstable-v1.xml
        ${TREELAND_PROTOCOLS_DATA_DIR}/treeland-output-uuid-head-unstable-v1.xml
        ${TREELAND_PROTOCOLS_DATA_DIR}/treeland-output-group-manager-unstable-v1.xml
        ${TREELAND_PROTOCOLS_DATA_DIR}/treeland-wallpaper-manager-unstable-v1.xml
)

# fix arm64 build failed relocation R_AARCH64_ADR_PREL_PG_HI21 against symbol
target_compile_options(display-wayland-client PRIVATE "-fpic")

# Shared so all plugins in the process reuse one wl_registry binding for
# zwlr_output_manager_v1 (Treeland mishandles multiple manager resources from
# the same client and can send mode objects belonging to another binding).
install(TARGETS display-wayland-client
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

# Workaround for wayland-scanner 1.26: it does not emit an extern declaration
# for interfaces referenced across protocol files. treeland-output-uuid-head's
# get_uuid new_id references treeland_output_uuid_v1_interface, which is defined
# in treeland-output-uuid-unstable-v1's generated code (same target). Force the
# uuid protocol header ahead of the generated uuid-head source to get the
# missing declaration (same approach as treeland's examples/test_output_manager).
set_source_files_properties(
    ${CMAKE_CURRENT_BINARY_DIR}/qwayland-treeland-output-uuid-head-unstable-v1.cpp
    PROPERTIES
        COMPILE_OPTIONS "-include;wayland-treeland-output-uuid-unstable-v1-client-protocol.h"
)

target_include_directories(display-wayland-client
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/wayland/client"
)

target_link_libraries(display-wayland-client
    PUBLIC
    ${QT_NS}::Core
    ${QT_NS}::Gui
    ${QT_NS}::WaylandClient
    PkgConfig::WaylandClient
)
###########################################
set(Display_Name display)
file(GLOB_RECURSE Display_SRCS
    "operation/*.cpp"
)

add_library(${Display_Name} MODULE
    ${Display_SRCS}
)

target_include_directories(${Display_Name} PUBLIC
    $<TARGET_PROPERTY:display-wayland-client,INTERFACE_INCLUDE_DIRECTORIES>
)

set(Display_Libraries
    ${DCC_FRAME_Library}
    ${QT_NS}::Gui
    ${QT_NS}::DBus
    ${QT_NS}::Quick
    ${QT_NS}::Concurrent
    ${DTK_NS}::Core
    ${QT_NS}::WaylandClient
    dcc-wallpaper-utils
)

target_link_libraries(${Display_Name} PRIVATE
    ${Display_Libraries}
    display-wayland-client
    PkgConfig::WaylandClient
)

dcc_install_plugin(NAME ${Display_Name} TARGET ${Display_Name})
#########################################
