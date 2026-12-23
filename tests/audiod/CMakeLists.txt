cmake_minimum_required(VERSION 3.25)
project(ivx_audiod_tests LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Core)
qt_standard_project_setup(REQUIRES 6.12)
foreach(check port node)
    qt_add_executable(${check}_check ${check}.cpp)
    target_include_directories(${check}_check PRIVATE ../../audiod ../../audio ../../ivi-core)
    target_link_libraries(${check}_check PRIVATE "${AUDIOD}" "${IVI_CORE}"
        "${YAML_ROOT}/usr/lib/x86_64-linux-gnu/libyaml.a" "${AUDIO}"
        "${PIPEWIRE_ROOT}/usr/lib/x86_64-linux-gnu/libpipewire-0.3.so.0" Qt6::Core)
endforeach()
