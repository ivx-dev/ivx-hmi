# For an image: a build with the target's own SDK (plugins/plugin.cmake). Nina's process has its node.
# Its line in the top-level CMakeLists.txt comes with its package in the image's recipe (meta-ivx).
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
ivx_plugin(narration SERVED PACKAGE nina_narration NODE Narration QML Narration.View IMPORTS ivx_plugin)
