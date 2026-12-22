# IVX Experience (L8) for ivx-hmi's CMake entry point: plain C++, no Qt.
# Bazel builds it as //experience:experience.
cmake_minimum_required(VERSION 3.25)
project(ivx_experience LANGUAGES CXX)
add_library(experience STATIC Reference.cpp Experience.h Reference.h)
target_include_directories(experience PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(experience PUBLIC cxx_std_17)
