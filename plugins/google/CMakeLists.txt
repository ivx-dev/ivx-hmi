# For an image: a build with the target's own SDK (plugins/plugin.cmake). Needs libcurl, and nlohmann-json's header.
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
if(NOT TARGET plugin_net)
    add_subdirectory(${CMAKE_SOURCE_DIR}/plugins/common/net ${CMAKE_BINARY_DIR}/plugin_net)
endif()
find_path(NLOHMANN_JSON_INCLUDE nlohmann/json.hpp REQUIRED)
ivx_plugin(google PACKAGE google NODE Google IMPORTS ivx_plugin UNITS ivx-google.service ivx-google.path ivx-google-again@.service
           SOURCES account/Account.cpp account/Grant.cpp account/Said.cpp INCLUDES account ${NLOHMANN_JSON_INCLUDE})
target_link_libraries(google PRIVATE plugin_net)
