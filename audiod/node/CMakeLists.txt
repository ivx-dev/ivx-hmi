# The audio service's node for a build with the target's own SDK: Artheia and nanopb
# generate as BUILD.bazel does, Theia's runtime is the SDK's (find_package(TheiaNode)).
set(gen ${CMAKE_CURRENT_BINARY_DIR}/fc)
set(lib apps/Audiod/lib)
set(proto system/ivxaudio/ivxaudio)
theia_generate(${CMAKE_CURRENT_SOURCE_DIR}/model Audiod ${gen}
    "${lib}/AudioPort.hh;${lib}/Log.hh;${lib}/ivxaudio_codecs.hh;proto/${proto}.proto;proto/${proto}.options")

# The messages alone, for a node that asks: no runtime comes with them.
theia_nanopb(${gen}/proto ${proto} ${CMAKE_CURRENT_BINARY_DIR})
add_library(ivxaudio_pb STATIC ${proto}.pb.c)
target_include_directories(ivxaudio_pb PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(ivxaudio_pb PUBLIC theia::view_node)
set_target_properties(ivxaudio_pb PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Which seat a turn was heard from: ../heard, whose files are committed.
set(heard system/heard_from/heard_from)
theia_nanopb(${CMAKE_CURRENT_SOURCE_DIR}/../heard/proto ${heard} ${CMAKE_CURRENT_BINARY_DIR})
add_library(heard_from_pb STATIC ${heard}.pb.c)
target_include_directories(heard_from_pb PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(heard_from_pb PUBLIC theia::view_node)
set_target_properties(heard_from_pb PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(audio_node STATIC AudioNode.cc ${gen}/${lib}/AudioPort.hh ${CMAKE_CURRENT_SOURCE_DIR}/../../log/TheiaSink.cc)
target_include_directories(audio_node PUBLIC . ../../audio PRIVATE ${gen}/apps/Audiod ../heard)
target_link_libraries(audio_node PUBLIC ivxaudio_pb heard_from_pb theia::runtime)
set_target_properties(ivxaudio_pb PROPERTIES IVX_PROTO_ROOT ${gen}/proto)
