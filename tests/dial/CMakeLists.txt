cmake_minimum_required(VERSION 3.25)
project(ivx_dial LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Network Quick)
qt_standard_project_setup(REQUIRES 6.12)

qt_add_executable(dial_host main.cpp)
qt_add_executable(presenter presenter.cpp)   # a fake one
target_link_libraries(presenter PRIVATE Qt6::Core)
target_include_directories(dial_host PRIVATE ../../ivi-core ../../experience "${SCAFFOLD}/radio-backend")
target_link_libraries(dial_host PRIVATE Qt6::Quick Qt6::Network "${IVI_CORE}" "${YAML_ROOT}/usr/lib/x86_64-linux-gnu/libyaml.a" "${WIRE}" "${DIAL_SITL}" "${OFFER}")
