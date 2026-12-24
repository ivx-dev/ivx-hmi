# As BUILD.bazel, for a build with the target's own SDK (IVX_THEIA).
set(message system/keyboard/keyboard)
theia_nanopb(${CMAKE_CURRENT_SOURCE_DIR}/proto ${message} ${CMAKE_CURRENT_BINARY_DIR})
add_library(keyboard_pb STATIC ${message}.pb.c)
target_include_directories(keyboard_pb PUBLIC ${CMAKE_CURRENT_BINARY_DIR} .)
target_link_libraries(keyboard_pb PUBLIC nina_page_pb ivx_plugin_pb theia::view_node)
