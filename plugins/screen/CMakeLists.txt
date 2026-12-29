# The node's messages and class, for ivi-core/node; and the folder, by which Nina has it.
include(${CMAKE_CURRENT_SOURCE_DIR}/../plugin.cmake)
ivx_plugin_messages(screen IMPORTS ivx_plugin)
target_include_directories(screen_pb PUBLIC . ${CMAKE_CURRENT_BINARY_DIR}/model)
add_custom_target(screen_model DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/model/model.h)
add_dependencies(screen_pb screen_model)

# Without the folder the node is not served and Nina has no such tools.
option(IVX_SCREEN "Install the plugin screen: Nina brings applications onto the screen by a word" OFF)
if(IVX_SCREEN)
    include(GNUInstallDirs)
    set(folder ${CMAKE_INSTALL_DATADIR}/ivx/plugins/screen)
    install(FILES plugin.yaml avatar.webp DESTINATION ${folder})
    install(DIRECTORY nina/ DESTINATION ${folder}/nina)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/messages.binpb ${CMAKE_CURRENT_BINARY_DIR}/bounds.options DESTINATION ${folder}/nina)
endif()
