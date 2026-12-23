# For an image: a build with the target's own SDK (plugins/plugin.cmake). Needs libcurl, and nlohmann-json's header.
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
if(NOT TARGET plugin_net)
    add_subdirectory(${CMAKE_SOURCE_DIR}/plugins/common/net ${CMAKE_BINARY_DIR}/plugin_net)
endif()
if(NOT TARGET vehicle_observer_pb)
    add_subdirectory(${CMAKE_SOURCE_DIR}/vehicle ${CMAKE_BINARY_DIR}/vehicle)
endif()
find_path(NLOHMANN_JSON_INCLUDE nlohmann/json.hpp REQUIRED)
ivx_plugin(weather PACKAGE weather NODE Weather QML Weather.View IMPORTS ivx_plugin USES vehicle_observer
           SOURCES forecast/Forecast.cpp forecast/Source.cpp INCLUDES forecast ${NLOHMANN_JSON_INCLUDE})
target_link_libraries(weather PRIVATE plugin_net)
