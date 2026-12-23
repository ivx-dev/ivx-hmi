# As BUILD.bazel, for a build with the target's own SDK (IVX_THEIA).
foreach(name ivx_plugin ivi_core)
    theia_nanopb(${CMAKE_CURRENT_SOURCE_DIR}/proto system/${name}/${name} ${CMAKE_CURRENT_BINARY_DIR})
    add_library(${name}_pb STATIC system/${name}/${name}.pb.c)
    target_include_directories(${name}_pb PUBLIC ${CMAKE_CURRENT_BINARY_DIR} .)
    target_link_libraries(${name}_pb PUBLIC theia::view_node)
    set_target_properties(${name}_pb PROPERTIES POSITION_INDEPENDENT_CODE ON)
endforeach()
