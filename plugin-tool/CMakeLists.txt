# ivx-plugin, the installer for development images. A project of its own, not part
# of the top-level build, so that a product image cannot get it by accident:
#   cmake -S plugin-tool -B DIR -G Ninja && cmake --build DIR && cmake --install DIR
# Bazel gives IVI_CORE and YAML_ROOT; without them this uses the target's own SDK.
cmake_minimum_required(VERSION 3.25)
project(ivx_plugin_tool LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Network)
qt_standard_project_setup(REQUIRES 6.12)
if(NOT CMAKE_BUILD_RPATH)  # Bazel's tests need theirs; nothing that is installed has one
    set(CMAKE_SKIP_RPATH ON)
endif()

qt_add_executable(ivx-plugin main.cpp Listing.cpp Listing.h Store.cpp Store.h ../market/Fetch.cpp ../market/Fetch.h)
target_include_directories(ivx-plugin PRIVATE ../ivi-core ../market)
if(IVI_CORE)
    target_link_libraries(ivx-plugin PRIVATE "${IVI_CORE}"
        "${YAML_ROOT}/usr/lib/x86_64-linux-gnu/libyaml.a" Qt6::Network)
else()
    add_subdirectory(../ivi-core ivi-core)
    target_link_libraries(ivx-plugin PRIVATE ivi-core Qt6::Network)
endif()

include(GNUInstallDirs)
install(TARGETS ivx-plugin RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
