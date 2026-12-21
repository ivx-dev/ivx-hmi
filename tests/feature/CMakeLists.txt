cmake_minimum_required(VERSION 3.25)
project(ivx_feature_probe LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Quick)
qt_standard_project_setup(REQUIRES 6.12)

qt_add_executable(feature_host main.cpp "${FRAMEWORK}/SnapshotModel.h")
target_include_directories(feature_host PRIVATE "${FRAMEWORK}" "${SCAFFOLD}/radio-backend")
target_link_libraries(feature_host PRIVATE Qt6::Quick "${RADIO_SITL}")
