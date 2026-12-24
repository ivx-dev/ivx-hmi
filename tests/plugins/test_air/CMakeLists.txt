# For an image: a build with the target's own SDK (plugins/plugin.cmake).
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
ivx_plugin(test-air PACKAGE test_air NODE TestAir QML TestAir.View IMPORTS ivx_plugin)
