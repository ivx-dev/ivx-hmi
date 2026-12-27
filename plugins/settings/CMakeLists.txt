# For an image: a build with the target's own SDK (plugins/plugin.cmake). Nina's process has its node.
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
ivx_plugin(settings SERVED PACKAGE nina_settings NODE Settings IMPORTS ivx_plugin nina_page USES ivi_core)
# DEVELOPMENT DOOR (market/README.md): a second marketplace's address, typed in Settings. OFF unless asked for (Yocto's
# PACKAGECONFIG[market-dev]); removed before any car goes to a person (owner, 27 Dec 2026).
option(IVX_MARKET_DEV_SOURCE "The Settings page sets a second marketplace (a development door)" OFF)
if(IVX_MARKET_DEV_SOURCE)
    target_compile_definitions(SettingsView PRIVATE IVX_MARKET_DEV_SOURCE)
endif()
