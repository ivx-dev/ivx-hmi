# For an image: a build with the target's own SDK (plugins/plugin.cmake).
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
ivx_plugin(videos PACKAGE videos NODE Videos IMPORTS ivx_plugin USES ivxaudio)
