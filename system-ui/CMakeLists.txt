# IVX System UI (engineering prototype v0.1). Two ways in:
# - Bazel (//system-ui:system-ui) gives the compiler, Qt, the pinned sysroot,
#   the libraries it built (AUDIOD, IVI_CORE, CORE_NODE, EXPERIENCE, AUDIO, WIRE) and the
#   Radio scaffold (RADIO), so the SITL radio feature is built in.
# - ivx-hmi's top-level CMakeLists.txt (the image's recipe, the SDK) gives the
#   sibling targets; libyaml, PipeWire and Wayland come from pkg-config, and
#   the radio feature is off (the shipped shell starts with no feature apps).
cmake_minimum_required(VERSION 3.25)
project(ivx_system_ui LANGUAGES C CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Network Quick)
qt_standard_project_setup(REQUIRES 6.12)

add_library(systemui STATIC
    Contracts.h FeatureModel.h FeatureModel.cpp Fonts.h Keyboard.h Keyboard.cpp LayoutManager.h
    PresentationHost.h PresentationHost.cpp PersonaComponent.h PersonaComponent.cpp AudioHost.h AudioHost.cpp AudioLink.h AudioLink.cpp Dials.h Dials.cpp DialScreens.h DialScreens.cpp Appearance.h ScreenByWord.h ScreenByWord.cpp Shell.h Visits.h Visits.cpp
    AglShell.h AglShell.cpp)
target_include_directories(systemui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../ivi-core" "${CMAKE_CURRENT_SOURCE_DIR}/../experience"
    "${CMAKE_CURRENT_SOURCE_DIR}/../audio" "${CMAKE_CURRENT_SOURCE_DIR}/../audiod" "${CMAKE_CURRENT_SOURCE_DIR}/../log"
    "${CMAKE_CURRENT_SOURCE_DIR}/../dials/port")
target_link_libraries(systemui PUBLIC Qt6::Quick Qt6::Network)
if(DEFINED WIRE)
    # AUD's PipeWire backend needs the PipeWire client library (the pinned noble one).
    target_include_directories(systemui PUBLIC "${RADIO}" "${RADIO}/radio-backend")
    target_compile_definitions(systemui PUBLIC IVX_FEATURE_RADIO)
    target_link_libraries(systemui PUBLIC "${AUDIOD}" "${IVI_CORE}" "${YAML_ROOT}/usr/lib/x86_64-linux-gnu/libyaml.a" "${EXPERIENCE}" "${AUDIO}" "${WIRE}"
        "${PIPEWIRE_ROOT}/usr/lib/x86_64-linux-gnu/libpipewire-0.3.so.0")
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(IVX_YAML REQUIRED IMPORTED_TARGET yaml-0.1)
    pkg_check_modules(IVX_PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
    target_link_libraries(systemui PUBLIC audiod ivi-core experience audio
        PkgConfig::IVX_YAML PkgConfig::IVX_PIPEWIRE)
    # agl_shell (AglShell.cpp) when agl-compositor's protocols are there.
    pkg_search_module(IVX_AGL_PROTOCOLS IMPORTED_TARGET agl-compositor-0.0.24-protocols agl-compositor-protocols)
    find_program(WAYLAND_SCANNER wayland-scanner)
    if(IVX_AGL_PROTOCOLS_FOUND AND WAYLAND_SCANNER)
        find_package(Qt6 6.12 REQUIRED COMPONENTS GuiPrivate)
        pkg_check_modules(IVX_WAYLAND REQUIRED IMPORTED_TARGET wayland-client)
        pkg_get_variable(agl_protocols "${IVX_AGL_PROTOCOLS_MODULE_NAME}" pkgdatadir)
        set(xml "${agl_protocols}/agl-shell.xml")
        add_custom_command(OUTPUT agl-shell-client-protocol.h
            COMMAND "${WAYLAND_SCANNER}" client-header "${xml}" agl-shell-client-protocol.h DEPENDS "${xml}")
        add_custom_command(OUTPUT agl-shell-protocol.c
            COMMAND "${WAYLAND_SCANNER}" private-code "${xml}" agl-shell-protocol.c DEPENDS "${xml}")
        target_sources(systemui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/agl-shell-client-protocol.h"
            "${CMAKE_CURRENT_BINARY_DIR}/agl-shell-protocol.c")
        target_include_directories(systemui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
        target_compile_definitions(systemui PRIVATE IVX_AGL_SHELL)
        target_link_libraries(systemui PUBLIC Qt6::GuiPrivate PkgConfig::IVX_WAYLAND)
        message(STATUS "System UI: agl_shell client built (${xml})")
    else()
        message(STATUS "System UI: no agl-compositor protocols; Home runs as an ordinary window")
    endif()
endif()

# The left pane under its rules (PaneKeeper.h), with their engine: from Bazel in PANE, or the target's own (IVX_PANE_RULES).
if(PANE)
    target_link_libraries(systemui PUBLIC "${PANE}")
    target_compile_definitions(systemui PUBLIC IVX_PANE_RULES)
elseif(IVX_PANE_RULES)
    target_link_libraries(systemui PUBLIC experience_pane)
    target_compile_definitions(systemui PUBLIC IVX_PANE_RULES)
endif()

set(qml Main.qml TopBar.qml Icon.qml Page.qml Orb.qml PersonaPanel.qml DialsNotice.qml Theme.qml)
list(TRANSFORM qml PREPEND "qml/")
foreach(file IN LISTS qml)
    get_filename_component(alias "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${alias}")
endforeach()
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(systemui URI IVX.SystemUI VERSION 1.0 QML_FILES ${qml})

qt_add_executable(ivx-system-ui main.cpp)
qt_add_executable(ivx-persona persona/main.cpp)
target_link_libraries(ivx-persona PRIVATE Qt6::Quick)
target_link_libraries(ivx-system-ui PRIVATE systemui systemuiplugin)
# Plugins that are nodes (ivi-core/node): with Theia's runtime, from Bazel in CORE_NODE,
# or the target's own (IVX_THEIA). This program exports it to their views. Without it
# such a plugin is refused.
if(IVX_THEIA)
    set(CORE_NODE core_node dials_port)
endif()
if(CORE_NODE)
    target_link_libraries(ivx-system-ui PRIVATE "${CORE_NODE}" systemui)
    target_link_options(ivx-system-ui PRIVATE -rdynamic "-Wl,--exclude-libs,libstdc++.a")
    target_compile_definitions(ivx-system-ui PRIVATE IVX_PLUGIN_NODES IVX_LOG_THEIA)  # IVX_LOG_THEIA: log/IvxLog.h, Theia's logger
endif()
if(TARGET core_web)
    set(CORE_WEB core_web)
elseif(CORE_WEB)
    find_package(Qt6 6.12 REQUIRED COMPONENTS WebEngineQuick)
    set(CORE_WEB "${CORE_WEB}" Qt6::WebEngineQuick)
endif()
if(CORE_WEB)
    target_link_libraries(ivx-system-ui PRIVATE ${CORE_WEB})
    target_compile_definitions(ivx-system-ui PRIVATE IVX_WEB_PAGES)
endif()
include(GNUInstallDirs)
install(TARGETS ivx-system-ui ivx-persona RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

if(TEST_MAIN)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(system_ui_test "${TEST_MAIN}")
    target_link_libraries(system_ui_test PRIVATE systemui systemuiplugin Qt6::Test)
endif()
if(TEST_DIALS)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(dials_ui_test "${TEST_DIALS}")
    target_link_libraries(dials_ui_test PRIVATE systemui systemuiplugin "${CORE_NODE}" systemui Qt6::Test)
endif()
if(TEST_DIALS_USB)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(dials_usb_ui_test "${TEST_DIALS_USB}")
    target_include_directories(dials_usb_ui_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")  # dials/usb/Pty.hh, dials/firmware
    target_link_libraries(dials_usb_ui_test PRIVATE systemui systemuiplugin "${CORE_NODE}" systemui Qt6::Test)
endif()
if(TEST_AUDIO)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(audio_ui_test "${TEST_AUDIO}")
    target_link_libraries(audio_ui_test PRIVATE systemui systemuiplugin Qt6::Test)
endif()
if(TEST_SERVICE)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(audio_service_ui_check "${TEST_SERVICE}")
    target_link_libraries(audio_service_ui_check PRIVATE systemui systemuiplugin Qt6::Test)
endif()
if(TEST_WEB_RADIO)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(web_radio_ui_check "${TEST_WEB_RADIO}")
    target_link_libraries(web_radio_ui_check PRIVATE systemui systemuiplugin Qt6::Test)
endif()
if(TEST_PANE)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(pane_ui_check "${TEST_PANE}")
    target_link_libraries(pane_ui_check PRIVATE systemui systemuiplugin Qt6::Test)
endif()
if(TEST_LIVE)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(live_ui_check "${TEST_LIVE}")
    target_link_libraries(live_ui_check PRIVATE systemui systemuiplugin Qt6::Test)
endif()
if(TEST_MENUS)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(menus_ui_check "${TEST_MENUS}")
    target_link_libraries(menus_ui_check PRIVATE systemui systemuiplugin Qt6::Test)
endif()
if(TEST_VISITS)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(visits_ui_check "${TEST_VISITS}")
    target_link_libraries(visits_ui_check PRIVATE systemui systemuiplugin Qt6::Test)
endif()
if(TEST_PLUGIN)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(plugin_ui_check "${TEST_PLUGIN}")
    target_link_libraries(plugin_ui_check PRIVATE systemui systemuiplugin Qt6::Test)
endif()
