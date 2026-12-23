# The Qt program: the view node's library slice as `artheia gen-fc` writes it for the composition SystemUi (its main
# is not used), Theia's runtime from source, and Qt.   -DWS=<workspace> -DTHEIA=<theia> -DNANOPB=<nanopb> -DGEN=<pb folder>
cmake_minimum_required(VERSION 3.16)
project(wire-view C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Gui Qml)
file(GLOB runtime ${THEIA}/platform/runtime/src/*.cc)
file(GLOB pb ${NANOPB}/pb_*.c)
add_library(runtime STATIC ${runtime} ${pb} ${GEN}/platform_runtime/runtime.pb.c ${GEN}/system/ivxlayer/ivxlayer.pb.c)
set_target_properties(runtime PROPERTIES AUTOMOC OFF)
target_include_directories(runtime PUBLIC ${THEIA}/platform/runtime/include ${GEN} ${NANOPB})
target_link_libraries(runtime PUBLIC pthread)
add_compile_definitions(QT_NO_KEYWORDS)  # Theia has a function of the name emit
add_executable(system_ui main.cpp RadioModel.cpp RadioModel.h RadioView_handlers.cc)
target_include_directories(system_ui PRIVATE . ../node ${WS}/apps/SystemUi)
target_link_libraries(system_ui PRIVATE runtime Qt6::Gui Qt6::Qml)
