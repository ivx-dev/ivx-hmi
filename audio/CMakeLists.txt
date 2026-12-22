# AUD's policy core and both backends, for a build with the target's own SDK.
# Bazel builds the same sources by itself (BUILD.bazel) and does not use this.
cmake_minimum_required(VERSION 3.25)
project(ivx_audio LANGUAGES CXX)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET GLOBAL libpipewire-0.3)

add_library(ivx-audio STATIC Policy.cpp PipeWire.cpp Simulated.cpp)
set_target_properties(ivx-audio PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(ivx-audio PUBLIC cxx_std_17)
target_include_directories(ivx-audio PUBLIC .)
target_link_libraries(ivx-audio PUBLIC PkgConfig::PIPEWIRE)
