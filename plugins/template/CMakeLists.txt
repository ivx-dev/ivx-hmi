# For an image: a build with the target's own SDK (plugins/plugin.cmake).
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
ivx_plugin(@PACKAGE@ PACKAGE @NAME@ NODE @CLS@ QML @CLS@.View IMPORTS ivx_plugin)
