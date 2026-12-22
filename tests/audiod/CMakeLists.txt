cmake_minimum_required(VERSION 3.25)
project(ivx_audiod_tests LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Core)
qt_standard_project_setup(REQUIRES 6.12)
qt_add_executable(port_check port.cpp)
target_include_directories(port_check PRIVATE ../../audiod ../../audio ../../ivi-core)
target_link_libraries(port_check PRIVATE "${AUDIOD}" "${IVI_CORE}"
    "${YAML_ROOT}/usr/lib/x86_64-linux-gnu/libyaml.a" "${AUDIO}"
    "${PIPEWIRE_ROOT}/usr/lib/x86_64-linux-gnu/libpipewire-0.3.so.0" Qt6::Core)
