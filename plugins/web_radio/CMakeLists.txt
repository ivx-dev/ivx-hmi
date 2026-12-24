# The web radio for a build with the target's own SDK (plugins/plugin.cmake).
include(${CMAKE_CURRENT_SOURCE_DIR}/../plugin.cmake)
if(NOT TARGET plugin_net)
    add_subdirectory(${CMAKE_SOURCE_DIR}/plugins/common/net ${CMAKE_BINARY_DIR}/plugin_net)
endif()
find_path(NLOHMANN_JSON_INCLUDE nlohmann/json.hpp REQUIRED)
ivx_plugin(web-radio PACKAGE web_radio NODE WebRadio QML WebRadio.View
    SOURCES radio/Directory.cpp radio/Mpd.cpp radio/Radio.cpp radio/Stations.cpp INCLUDES radio ${NLOHMANN_JSON_INCLUDE}
    IMPORTS ivx_plugin USES ivxaudio)
target_link_libraries(web_radio PRIVATE plugin_net)
