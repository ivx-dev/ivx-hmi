# For an image: a build with the target's own SDK (plugins/plugin.cmake).
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
ivx_plugin(weather PACKAGE weather NODE Weather QML Weather.View IMPORTS ivx_plugin)
