# For an image: a build with the target's own SDK (plugins/plugin.cmake).
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
if(NOT TARGET vehicle_observer_pb)
    add_subdirectory(${CMAKE_SOURCE_DIR}/vehicle ${CMAKE_BINARY_DIR}/vehicle)
endif()
ivx_plugin(hvac PACKAGE hvac NODE Hvac QML Hvac.View INCLUDES ${CMAKE_SOURCE_DIR}/vehicle/link IMPORTS ivx_plugin USES vehicle_observer)
