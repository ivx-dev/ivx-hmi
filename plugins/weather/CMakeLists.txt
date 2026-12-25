# For an image: a build with the target's own SDK (plugins/plugin.cmake). Needs libcurl, and nlohmann-json's header.
include(${CMAKE_SOURCE_DIR}/plugins/plugin.cmake)
if(NOT TARGET plugin_net)
    add_subdirectory(${CMAKE_SOURCE_DIR}/plugins/common/net ${CMAKE_BINARY_DIR}/plugin_net)
endif()
if(NOT TARGET vehicle_observer_pb)
    add_subdirectory(${CMAKE_SOURCE_DIR}/vehicle ${CMAKE_BINARY_DIR}/vehicle)
endif()
find_path(NLOHMANN_JSON_INCLUDE nlohmann/json.hpp REQUIRED)
# Whom MET Norway can reach about this image's questions (README.md): the image says it. Without it the weather asks nobody.
set(IVX_WEATHER_CONTACT "" CACHE STRING "An address or a page of whoever runs this image")
if(NOT IVX_WEATHER_CONTACT)
    message(WARNING "IVX_WEATHER_CONTACT is empty: the weather will ask nobody and have no forecast")
endif()
ivx_plugin(weather PACKAGE weather NODE Weather IMPORTS ivx_plugin USES vehicle_observer
           SOURCES forecast/Forecast.cpp forecast/Source.cpp INCLUDES forecast ${NLOHMANN_JSON_INCLUDE}
           ENV IVX_WEATHER_CONTACT=${IVX_WEATHER_CONTACT})
target_link_libraries(weather PRIVATE plugin_net)

# For the emulator's image, never for a car's.
option(IVX_WEATHER_STANDIN "Build and install the weather service's stand-in" OFF)
if(IVX_WEATHER_STANDIN)
    find_package(Threads REQUIRED)
    add_executable(weather-standin standin/weather-standin.cpp)
    target_link_libraries(weather-standin PRIVATE plugin_net Threads::Threads)
    install(TARGETS weather-standin RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ivx)
endif()
