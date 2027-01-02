# For an image: a build with the target's own SDK (plugins/plugin.cmake).
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
ivx_plugin(wifi PACKAGE wifi NODE Wifi QML Wifi.View IMPORTS ivx_plugin)

# sd-bus, how the process speaks to connman: the SDK's libsystemd. plugin.cmake takes no further library, so it is linked here.
find_package(PkgConfig REQUIRED)
pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
target_link_libraries(wifi PRIVATE PkgConfig::SYSTEMD)
