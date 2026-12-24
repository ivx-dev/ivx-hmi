# As BUILD.bazel, for a build with the target's own SDK (IVX_THEIA).
foreach(name ivx_plugin ivi_core nina_page)
    theia_nanopb(${CMAKE_CURRENT_SOURCE_DIR}/proto system/${name}/${name} ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/proto)
    add_library(${name}_pb STATIC system/${name}/${name}.pb.c)
    target_include_directories(${name}_pb PUBLIC ${CMAKE_CURRENT_BINARY_DIR} .)
    target_link_libraries(${name}_pb PUBLIC theia::view_node)
    set_target_properties(${name}_pb PROPERTIES POSITION_INDEPENDENT_CODE ON)
endforeach()
target_link_libraries(nina_page_pb PUBLIC ivx_plugin_pb)
target_link_libraries(ivi_core_pb PUBLIC ivx_plugin_pb)
set_target_properties(ivx_plugin_pb nina_page_pb PROPERTIES IVX_PROTO_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/proto)

# For a plugin's process, and for its view: the view gets headers only, no runtime.
add_library(plugin_process STATIC Attach.cc Kept.cc Settings.cc)
target_include_directories(plugin_process PUBLIC .)
target_link_libraries(plugin_process PUBLIC ivx_plugin_pb theia::runtime)
add_library(plugin_view INTERFACE)
target_include_directories(plugin_view INTERFACE .)
target_link_libraries(plugin_view INTERFACE ivx_plugin_pb theia::view_node Qt6::Core)
