# As BUILD.bazel, for a build with the target's own SDK (IVX_THEIA).
set(sm system/services/sm/sm)
theia_nanopb(${PROJECT_SOURCE_DIR}/vehicle/proto ${sm} ${CMAKE_CURRENT_BINARY_DIR})
set(supervisor system/supervisor/supervisor)
theia_nanopb(${CMAKE_CURRENT_SOURCE_DIR}/proto ${supervisor} ${CMAKE_CURRENT_BINARY_DIR})
add_library(core_node STATIC CoreNode.cc ${PROJECT_SOURCE_DIR}/vehicle/state/CarWatch.cc Hearing.cc Marketplace.cc SupervisorWatch.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/../../log/TheiaSink.cc ${sm}.pb.c ${supervisor}.pb.c)
target_compile_definitions(core_node PRIVATE QT_NO_KEYWORDS)
# DEVELOPMENT DOOR (market/README.md): the forward of a second marketplace's address to ivx-plugind. OFF unless asked for (Yocto's
# PACKAGECONFIG[market-dev]); removed before any car goes to a person (owner, 27 Dec 2026).
option(IVX_MARKET_DEV_SOURCE "IVI Core forwards a second marketplace's address (a development door)" OFF)
if(IVX_MARKET_DEV_SOURCE)
    target_compile_definitions(core_node PRIVATE IVX_MARKET_DEV_SOURCE)
endif()
target_include_directories(core_node PRIVATE . .. ${PROJECT_SOURCE_DIR}/vehicle/state ${CMAKE_CURRENT_SOURCE_DIR}/../../log ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(core_node PUBLIC ivi_core_pb ivx_plugin_pb dials_pb keyboard_pb screen_pb plugin_process theia::node_library Qt6::Core)

# The installer's word to IVI Core about one plugin (ivx-docs, IVX-HMI-LIVE).
add_executable(ivx-plugins ivx-plugins.cc)
target_link_libraries(ivx-plugins PRIVATE ivi_core_pb ivx_plugin_pb theia::runtime)
install(TARGETS ivx-plugins RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ivx)
