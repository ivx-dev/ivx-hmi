# For an image: a build with the target's own SDK (plugins/plugin.cmake).
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
ivx_plugin(counter PACKAGE counter NODE Counter QML Counter.View IMPORTS ivx_plugin)
