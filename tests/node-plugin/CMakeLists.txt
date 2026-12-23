cmake_minimum_required(VERSION 3.25)
project(ivx_node_plugin_tests LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Quick Test)
qt_standard_project_setup(REQUIRES 6.12)

qt_add_executable(node_plugin_check check.cpp)
target_include_directories(node_plugin_check PRIVATE "${FAKE_MPD}")
target_link_libraries(node_plugin_check PRIVATE Qt6::Core)

# A host of node libraries exports Theia's runtime to them (ivi-core/node).
qt_add_executable(core_host core_host.cpp)
target_include_directories(core_host PRIVATE ../../ivi-core)
target_link_libraries(core_host PRIVATE "${CORE_NODE}" "${IVI_CORE}" "${YAML_ROOT}/usr/lib/x86_64-linux-gnu/libyaml.a"
    Qt6::Quick Qt6::Network Qt6::Test)
target_link_options(core_host PRIVATE -rdynamic "-Wl,--exclude-libs,libstdc++.a")
