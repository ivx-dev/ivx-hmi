# The connection to the Databroker, for a build with the target's own SDK; also from another repository, by this folder alone:
#   add_subdirectory(<ivx-hmi>/vehicle/link vehicle_link)      target_link_libraries(... vehicle_link)
# Needs gRPC and Protobuf, in the image and to build. Requests.h needs neither: include this folder.
find_package(Protobuf CONFIG REQUIRED)
find_package(gRPC CONFIG REQUIRED)
find_program(PROTOC protoc REQUIRED)  # by name: a kit has no protobuf::protoc for its target
find_program(GRPC_CPP_PLUGIN grpc_cpp_plugin REQUIRED)
add_library(vehicle_link STATIC Broker.cpp proto/kuksa/val/v2/types.proto proto/kuksa/val/v2/val.proto)
set_target_properties(vehicle_link PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(vehicle_link PUBLIC cxx_std_20)
target_link_libraries(vehicle_link PUBLIC protobuf::libprotobuf gRPC::grpc++)
target_include_directories(vehicle_link PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/kuksa)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/kuksa)
# Protobuf's own types (google/protobuf/timestamp.proto): a kit's protoc for the host may bring none (ivx-sdk's has none), the
# target's headers have them; find_path looks in the target's sysroot by itself, and in the system's on a native build.
find_path(PROTOBUF_PROTO_DIR google/protobuf/timestamp.proto)
if(NOT PROTOBUF_PROTO_DIR)
    message(FATAL_ERROR "vehicle/link: google/protobuf/timestamp.proto is nowhere to be found: it needs Protobuf's own .proto files (its development part)")
endif()
set(from PROTOC_EXE ${PROTOC} IMPORT_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/proto ${PROTOBUF_PROTO_DIR} PROTOC_OUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/kuksa)
protobuf_generate(TARGET vehicle_link LANGUAGE cpp ${from})
protobuf_generate(TARGET vehicle_link LANGUAGE grpc GENERATE_EXTENSIONS .grpc.pb.h .grpc.pb.cc
    PLUGIN protoc-gen-grpc=${GRPC_CPP_PLUGIN} ${from})
