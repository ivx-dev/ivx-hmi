# IVI Core's pages of plugins (WebPages.h), with Qt WebEngine. Bazel builds this alone; else the top CMakeLists.txt takes
# it where the target has the engine.
cmake_minimum_required(VERSION 3.25)
project(ivx_core_web LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Quick WebEngineQuick)
qt_standard_project_setup(REQUIRES 6.12)
qt_add_resources(web web.qrc)
add_library(core_web STATIC WebPages.cpp ${web})
target_include_directories(core_web PUBLIC ..)
target_link_libraries(core_web PUBLIC Qt6::Quick Qt6::WebEngineQuick)
