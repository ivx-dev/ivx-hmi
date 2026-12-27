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
target_compile_options(${target} PRIVATE -fno-gnu-unique)  # with a unique symbol it could never be unloaded
if(NOT PANEL)
    set(PANEL "${app}/Panel.qml")
endif()
set_source_files_properties("${PANEL}" PROPERTIES QT_RESOURCE_ALIAS "Panel.qml")
set(qml "${PANEL}")
if(CARD)
    set_source_files_properties("${CARD}" PROPERTIES QT_RESOURCE_ALIAS "Card.qml")
    list(APPEND qml "${CARD}")
endif()
qt_add_resources(${target} panel
    PREFIX "/ivx/${id}"
    FILES ${qml}
)

# One process per feature instance. Only Core loads the app library.
string(JSON backend GET "${manifest}" backend)
string(JSON digest GET "${manifest}" contractSha256)
add_executable(${backend} "${SCAFFOLD}/${backend}/Stub.cpp")
target_compile_definitions(${backend} PRIVATE IVX_CONTRACT_HASH="${digest}")
target_link_libraries(${backend} PRIVATE Qt6::Core "${WIRE}")
target_include_directories(${backend} PRIVATE "${SCAFFOLD}/${backend}")
