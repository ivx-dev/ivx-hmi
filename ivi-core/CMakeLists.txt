# IVI Core. Bazel gives CONTRACT and YAML_ROOT; without them this builds with the
# target's own SDK. CONTRACT is the file whose hash a generated feature's backend
# must know: without it such a feature is refused, and plugins are not concerned.
cmake_minimum_required(VERSION 3.25)
project(ivx_ivi_core LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Network Quick)
qt_standard_project_setup(REQUIRES 6.12)

if(CONTRACT)
    file(SHA256 "${CONTRACT}" contract_hash)
else()
    set(contract_hash "none")
endif()
# In the library itself, for who has only libivi-core.a; Registry.cpp names it.
qt_add_resources(catalog catalog/catalog.qrc)
qt_add_big_resources(scenes catalog/scenes.qrc)
add_library(ivi-core STATIC ${catalog} ${scenes} Car.h HostModel.h NodeModel.cpp NodeModel.h Plugin.cpp Plugin.h PluginNodes.h Scheme.h
    ProjectionSurface.cpp ProjectionSurface.h Registry.cpp Registry.h SnapshotModel.h WebPages.h Yaml.cpp Yaml.h)
target_compile_definitions(ivi-core PRIVATE IVX_CONTRACT_HASH="${contract_hash}")
target_include_directories(ivi-core PUBLIC . PRIVATE ../framework)
if(YAML_ROOT)
    target_include_directories(ivi-core PRIVATE "${YAML_ROOT}/usr/include")
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(YAML REQUIRED IMPORTED_TARGET GLOBAL yaml-0.1)
    target_link_libraries(ivi-core PUBLIC PkgConfig::YAML)
endif()
target_link_libraries(ivi-core PUBLIC Qt6::Quick Qt6::Network)
