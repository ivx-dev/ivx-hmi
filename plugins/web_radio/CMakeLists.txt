# The web radio for a build with the target's own SDK (plugins/plugin.cmake).
include(${CMAKE_CURRENT_SOURCE_DIR}/../plugin.cmake)
ivx_plugin(web-radio PACKAGE web_radio NODE WebRadio QML WebRadio.View
    SOURCES radio/Mpd.cpp radio/Played.cpp radio/Radio.cpp radio/Stations.cpp INCLUDES radio
    IMPORTS ivx_plugin USES ivxaudio)
