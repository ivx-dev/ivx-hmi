cmake_minimum_required(VERSION 3.25)
project(ivx_feature LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Core)
qt_standard_project_setup(REQUIRES 6.12)

file(READ "${SCAFFOLD}/manifest.json" manifest)
string(JSON id GET "${manifest}" id)
string(JSON target GET "${manifest}" app)
set(app "${SCAFFOLD}/${target}")
add_library(${target} MODULE "${app}/Plugin.cpp")
target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(${target} PRIVATE Qt6::Core)
if(NOT PANEL)
    set(PANEL "${app}/Panel.qml")
endif()
set_source_files_properties("${PANEL}" PROPERTIES QT_RESOURCE_ALIAS "Panel.qml")
qt_add_resources(${target} panel
    PREFIX "/ivx/${id}"
    FILES "${PANEL}"
)
