cmake_minimum_required(VERSION 3.25)
project(ivx_feature_probe LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Network Quick)
qt_standard_project_setup(REQUIRES 6.12)

qt_add_executable(feature_host main.cpp)
target_include_directories(feature_host PRIVATE ../../ivi-core "${SCAFFOLD}/radio-backend")
target_link_libraries(feature_host PRIVATE Qt6::Quick Qt6::Network "${IVI_CORE}" "${YAML_ROOT}/usr/lib/x86_64-linux-gnu/libyaml.a" "${WIRE}" "${RADIO_SITL}")
