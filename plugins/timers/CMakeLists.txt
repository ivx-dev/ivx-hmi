# For an image: a build with the target's own SDK (plugins/plugin.cmake). Nina's process has its node.
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
ivx_plugin(timers SERVED PACKAGE nina_timers NODE Timers IMPORTS ivx_plugin)
