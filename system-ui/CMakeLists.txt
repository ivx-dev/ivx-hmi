# IVX System UI (engineering prototype v0.1). Built through //system-ui:system-ui;
# Bazel supplies the compiler, Qt, the sysroot, Core and the Radio scaffold.
cmake_minimum_required(VERSION 3.25)
project(ivx_system_ui LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Network Quick)
qt_standard_project_setup(REQUIRES 6.12)

add_library(systemui STATIC
    Contracts.h FeatureModel.h FeatureModel.cpp LayoutManager.h
    PresentationHost.h PresentationHost.cpp PersonaComponent.h PersonaComponent.cpp AudioHost.h AudioHost.cpp AudioLink.h AudioLink.cpp Shell.h)
target_include_directories(systemui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../ivi-core" "${CMAKE_CURRENT_SOURCE_DIR}/../experience"
    "${CMAKE_CURRENT_SOURCE_DIR}/../audio" "${CMAKE_CURRENT_SOURCE_DIR}/../audiod"
    "${RADIO}" "${RADIO}/radio-backend")
# AUD's PipeWire backend needs the PipeWire client library (the pinned noble
# one on the host; the image's own on the target).
target_link_libraries(systemui PUBLIC Qt6::Quick Qt6::Network "${AUDIOD}" "${IVI_CORE}" "${YAML_ROOT}/usr/lib/x86_64-linux-gnu/libyaml.a" "${EXPERIENCE}" "${AUDIO}" "${WIRE}"
    "${PIPEWIRE_ROOT}/usr/lib/x86_64-linux-gnu/libpipewire-0.3.so.0")

set(qml Main.qml TopBar.qml HomeGrid.qml Slot.qml PersonaPanel.qml Theme.qml)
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

if(TEST_MAIN)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(system_ui_test "${TEST_MAIN}")
    target_link_libraries(system_ui_test PRIVATE systemui systemuiplugin Qt6::Test)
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
if(TEST_PLUGIN)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(plugin_ui_check "${TEST_PLUGIN}")
    target_link_libraries(plugin_ui_check PRIVATE systemui systemuiplugin Qt6::Test)
endif()
