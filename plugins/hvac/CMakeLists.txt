# For an image: a build with the target's own SDK (plugins/plugin.cmake). Needs gRPC and Protobuf (vehicle/link).
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
if(NOT TARGET vehicle_link)
    add_subdirectory(${CMAKE_SOURCE_DIR}/vehicle/link ${CMAKE_BINARY_DIR}/vehicle_link)
endif()
# Where this image's Databroker is, and with which tokens (vehicle/README.md): NAME=VALUE each, a list. Without it nothing is
# known of the climate; without _ACTUATE nothing may be set, which is what an image for a real vehicle has.
set(IVX_HVAC_VEHICLE "" CACHE STRING "IVX_VEHICLE_BROKER=host:port and what belongs to it")
if(NOT IVX_HVAC_VEHICLE)
    message(WARNING "IVX_HVAC_VEHICLE is empty: the climate will know nothing of the vehicle")
endif()
ivx_plugin(hvac PACKAGE hvac NODE Hvac QML Hvac.View IMPORTS ivx_plugin ENV ${IVX_HVAC_VEHICLE})
target_link_libraries(hvac PRIVATE vehicle_link)
