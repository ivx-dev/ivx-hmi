cmake_minimum_required(VERSION 3.25)
project(ivx_node_plugin_tests LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Quick Network Test WebEngineQuick)
qt_standard_project_setup(REQUIRES 6.12)

set(core "${IVI_CORE}" "${YAML_ROOT}/usr/lib/x86_64-linux-gnu/libyaml.a" Qt6::Quick Qt6::Network Qt6::Test)

# -DRIG=ON: the rig itself, the general check and the host of IVI Core (BUILD.bazel :rig).
if(RIG)
    qt_add_executable(plugin_check plugin_check.cpp)
    target_include_directories(plugin_check PRIVATE . ../../ivi-core)
    target_link_libraries(plugin_check PRIVATE ${core})

    # A host of node libraries exports Theia's runtime to them (ivi-core/node).
    qt_add_executable(core_host core_host.cpp)
    target_include_directories(core_host PRIVATE ../../ivi-core ../../system-ui)
    target_link_libraries(core_host PRIVATE "${CORE_NODE}" "${CORE_WEB}" ${core} Qt6::WebEngineQuick)
    target_link_options(core_host PRIVATE -rdynamic "-Wl,--exclude-libs,libstdc++.a")
endif()

# -DOWN=<whole paths>: a plugin's own checks, NAME.cpp as NAME_check, of this tree's plugins or of one outside (plugins.bzl
# own_checks), with the folders of its stand-ins in FAKES.
foreach(source IN LISTS OWN)
    cmake_path(GET source STEM program)
    string(APPEND program _check)
    qt_add_executable(${program} ${source})
    target_include_directories(${program} PRIVATE . ../../ivi-core ${FAKES})
    target_link_libraries(${program} PRIVATE ${core})
endforeach()
