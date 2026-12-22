# The web radio's view, a library that IVI Core loads (ivi-core/README.md).
# Built through //plugins/web-radio:view.
cmake_minimum_required(VERSION 3.25)
project(web_radio_view LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Core)
qt_standard_project_setup(REQUIRES 6.12)
set(CMAKE_SKIP_RPATH ON)  # what loads a view has its libraries; a search path in it is a fault
add_library(web-radio-view MODULE View.cpp)
target_include_directories(web-radio-view PRIVATE ../../ivi-core)
target_link_libraries(web-radio-view PRIVATE Qt6::Core)
# The same bytes from any folder: no id made from it. Qt writes the files' times into
# the resources too: set QT_RCC_SOURCE_DATE_OVERRIDE to the commit's time.
target_link_options(web-radio-view PRIVATE "-Wl,--build-id=none")
qt_add_resources(web-radio-view "web-radio-view-qml" PREFIX "/qt/qml/WebRadio/View" FILES
    qmldir Card.qml Control.qml Controls.qml Look.qml Panel.qml Radio.qml Status.qml Symbol.qml)

# Beside the plugin.yaml and the module that Nina's package brings.
include(GNUInstallDirs)
install(TARGETS web-radio-view LIBRARY
    DESTINATION "${CMAKE_INSTALL_DATADIR}/ivx/plugins/web-radio/view/${CMAKE_SYSTEM_PROCESSOR}")
