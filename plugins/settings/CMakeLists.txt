# For an image: a build with the target's own SDK (plugins/plugin.cmake). Nina's process has its node.
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
ivx_plugin(settings SERVED PACKAGE nina_settings NODE Settings IMPORTS ivx_plugin nina_page USES ivi_core)
