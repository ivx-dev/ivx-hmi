# Native C++/QML host smoke (IVX-IMP M0-AC01, IMP-WP05). Built through
# //tests/smoke:smoke; Bazel supplies the compiler, Qt and the library sysroot.
cmake_minimum_required(VERSION 3.25)
project(ivx_hmi_smoke LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Quick)
qt_standard_project_setup(REQUIRES 6.12)
qt_add_executable(smoke main.cpp)
qt_add_qml_module(smoke URI IVX.Smoke VERSION 1.0 QML_FILES Main.qml)
target_link_libraries(smoke PRIVATE Qt6::Quick)
