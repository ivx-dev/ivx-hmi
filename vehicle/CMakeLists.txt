# As BUILD.bazel, for a build with the target's own SDK (IVX_THEIA). Added by who asks the observer.
set(message system/vehicle_observer/vehicle_observer)
theia_nanopb(${CMAKE_CURRENT_SOURCE_DIR}/proto ${message} ${CMAKE_CURRENT_BINARY_DIR})
add_library(vehicle_observer_pb STATIC ${message}.pb.c)
target_include_directories(vehicle_observer_pb PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(vehicle_observer_pb PUBLIC theia::view_node)
set_target_properties(vehicle_observer_pb PROPERTIES POSITION_INDEPENDENT_CODE ON)

# For the emulator's image, never for a car's.
option(IVX_VEHICLE_STANDIN "Build and install the Vehicle Observer's stand-in" OFF)
if(IVX_VEHICLE_STANDIN)
    set(sm system/services/sm/sm)
    theia_nanopb(${CMAKE_CURRENT_SOURCE_DIR}/proto ${sm} ${CMAKE_CURRENT_BINARY_DIR})
    add_executable(vehicle-standin lib/main.cc standin.cc ${sm}.pb.c)
    target_include_directories(vehicle-standin PRIVATE . ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(vehicle-standin PRIVATE vehicle_observer_pb theia::runtime theia::tombstone)
    install(TARGETS vehicle-standin RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ivx)
endif()
