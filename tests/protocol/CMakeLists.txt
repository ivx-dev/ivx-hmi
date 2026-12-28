cmake_minimum_required(VERSION 3.25)
project(ivx_protocol_tests LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Network Quick)
qt_standard_project_setup(REQUIRES 6.12)

# The reader's own test, to be called and not to be main: only main may end without a return.
file(READ ../plugin/manifest_check.cpp cases)
string(REGEX REPLACE "}[ \n]*$" "    return 0;\n}\n" cases "${cases}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/manifest_cases.h" "${cases}")

qt_add_executable(schema_check schema_check.cpp)
target_include_directories(schema_check PRIVATE ../../ivi-core "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(schema_check PRIVATE Qt6::Quick Qt6::Network "${IVI_CORE}"
    "${YAML_ROOT}/usr/lib/x86_64-linux-gnu/libyaml.a")
