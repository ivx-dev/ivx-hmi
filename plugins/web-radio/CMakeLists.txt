# The web radio's view, a library that IVI Core loads (ivi-core/README.md).
# Built through //plugins/web-radio:view.
cmake_minimum_required(VERSION 3.25)
project(web_radio_view LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Core)
qt_standard_project_setup(REQUIRES 6.12)
add_library(web-radio-view MODULE View.cpp)
target_include_directories(web-radio-view PRIVATE ../../ivi-core)
target_link_libraries(web-radio-view PRIVATE Qt6::Core)
qt_add_resources(web-radio-view "web-radio-view-qml" PREFIX "/qt/qml/WebRadio/View" FILES
    qmldir Card.qml Control.qml Controls.qml Look.qml Panel.qml Radio.qml Status.qml Symbol.qml)
