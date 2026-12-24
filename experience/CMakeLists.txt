# IVX Experience (L8) for ivx-hmi's CMake entry point: plain C++, no Qt.
# Bazel builds it as //experience:experience.
cmake_minimum_required(VERSION 3.25)
project(ivx_experience LANGUAGES CXX)
add_library(experience STATIC Reference.cpp Experience.h Reference.h)
target_include_directories(experience PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(experience PUBLIC cxx_std_17)

# The left pane under its rules, with their engine: metis' runtime (meta-ivx metis-rt).
if(IVX_PANE_RULES)
    find_path(METIS_RT_INCLUDE metis_rt.h REQUIRED)
    find_library(METIS_RT_LIBRARY metis_rt REQUIRED)
    add_library(experience_pane STATIC Pane.cpp Pane.h rules/Rules.h)
    target_link_libraries(experience_pane PUBLIC experience "${METIS_RT_LIBRARY}")
    target_include_directories(experience_pane PRIVATE "${METIS_RT_INCLUDE}")
    include(GNUInstallDirs)
    install(FILES rules/experience.rules DESTINATION "${CMAKE_INSTALL_DATADIR}/ivx")
endif()
