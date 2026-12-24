# As BUILD.bazel, for a build with the target's own SDK (IVX_THEIA).
set(message system/dials/dials)
theia_nanopb(${CMAKE_CURRENT_SOURCE_DIR}/proto ${message} ${CMAKE_CURRENT_BINARY_DIR})
add_library(dials_pb STATIC ${message}.pb.c)
target_include_directories(dials_pb PUBLIC ${CMAKE_CURRENT_BINARY_DIR} .)
target_link_libraries(dials_pb PUBLIC theia::view_node)

# For the emulator's image, never for a car's.
option(IVX_DIALS_STANDIN "Build and install the dials' stand-in, six keys of a keyboard" OFF)
if(IVX_DIALS_STANDIN)
    add_executable(dials-standin lib/main.cc standin.cc)
    target_link_libraries(dials-standin PRIVATE dials_pb theia::runtime theia::tombstone)
    install(TARGETS dials-standin RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ivx)
endif()
