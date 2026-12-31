# For an image: a build with the target's own SDK (plugins/plugin.cmake). Needs libcurl and expat.
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
if(NOT TARGET plugin_net)
    add_subdirectory(${CMAKE_SOURCE_DIR}/plugins/common/net ${CMAKE_BINARY_DIR}/plugin_net)
endif()
find_package(EXPAT REQUIRED)
ivx_plugin(feeds PACKAGE feeds NODE Feeds QML Feeds.View IMPORTS ivx_plugin USES nina_intents
           SOURCES news/Fetch.cpp news/News.cpp news/Story.cpp INCLUDES news)
target_link_libraries(feeds PRIVATE plugin_net EXPAT::EXPAT)
