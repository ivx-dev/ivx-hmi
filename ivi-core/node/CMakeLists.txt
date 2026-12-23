# As BUILD.bazel, for a build with the target's own SDK (IVX_THEIA).
add_library(core_node STATIC CoreNode.cc)
target_compile_definitions(core_node PRIVATE QT_NO_KEYWORDS)
target_include_directories(core_node PRIVATE . ..)
target_link_libraries(core_node PUBLIC ivi_core_pb ivx_plugin_pb theia::node_library Qt6::Core)
