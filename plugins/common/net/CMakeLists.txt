# For an image: only a plugin that reads from the internet adds this folder, so only it needs libcurl.
#   if(NOT TARGET plugin_net)
#       add_subdirectory(${CMAKE_SOURCE_DIR}/plugins/common/net ${CMAKE_BINARY_DIR}/plugin_net)
#   endif()
find_package(CURL REQUIRED)
add_library(plugin_net STATIC Get.cpp NetWatch.cpp)
target_include_directories(plugin_net PUBLIC .)
target_link_libraries(plugin_net PUBLIC CURL::libcurl)
