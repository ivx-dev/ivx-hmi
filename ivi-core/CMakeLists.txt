cmake_minimum_required(VERSION 3.25)
project(ivx_ivi_core LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Network Quick)
qt_standard_project_setup(REQUIRES 6.12)

file(SHA256 "${CONTRACT}" contract_hash)
add_library(ivi-core STATIC HostModel.h Plugin.cpp Plugin.h PluginModel.cpp PluginModel.h
    Registry.cpp Registry.h SnapshotModel.h Yaml.cpp Yaml.h)
target_compile_definitions(ivi-core PRIVATE IVX_CONTRACT_HASH="${contract_hash}")
target_include_directories(ivi-core PRIVATE ../framework "${YAML_ROOT}/usr/include")
target_link_libraries(ivi-core PUBLIC Qt6::Quick Qt6::Network)
