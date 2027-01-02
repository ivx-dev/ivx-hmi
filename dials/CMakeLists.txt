# As BUILD.bazel, for a build with the target's own SDK (IVX_THEIA).
set(message system/dials/dials)
theia_nanopb(${CMAKE_CURRENT_SOURCE_DIR}/proto ${message} ${CMAKE_CURRENT_BINARY_DIR})
add_library(dials_pb STATIC ${message}.pb.c)
target_include_directories(dials_pb PUBLIC ${CMAKE_CURRENT_BINARY_DIR} .)
target_link_libraries(dials_pb PUBLIC theia::view_node)

# The System UI's end.
add_library(dials_port STATIC port/DialPort.cc)
target_compile_features(dials_port PRIVATE cxx_std_20)
target_compile_definitions(dials_port PRIVATE QT_NO_KEYWORDS)
target_include_directories(dials_port PRIVATE . ../ivi-core ../log)
target_link_libraries(dials_port PUBLIC dials_pb theia::runtime Qt6::Core)

# For the emulator's image, never for a car's.
option(IVX_DIALS_STANDIN "Build and install the dials' stand-in, six keys of a keyboard" OFF)
if(IVX_DIALS_STANDIN)
    add_executable(dials-standin lib/main.cc standin.cc)
    target_link_libraries(dials-standin PRIVATE dials_pb theia::runtime theia::tombstone)
    install(TARGETS dials-standin RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ivx)
endif()

# For a car whose two dials are boards on USB (usb/README.md). Never together with the stand-in: they have one address.
option(IVX_DIALS_USB "Build and install what reads the dials on USB, its udev rule, its file of Theia's tree and its folders" OFF)
if(IVX_DIALS_USB)
    add_executable(dials-usb lib/main.cc usb/usb.cc usb/Reader.cc)
    target_include_directories(dials-usb PRIVATE ..)
    target_link_libraries(dials-usb PRIVATE dials_pb theia::runtime theia::tombstone)
    install(TARGETS dials-usb RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ivx)
    install(FILES usb/70-ivx-dials.rules DESTINATION lib/udev/rules.d)
    include(GNUInstallDirs)
    include(usb/tree.cmake)
    dials_tree(OUT ${CMAKE_CURRENT_BINARY_DIR}/tree LIBEXECDIR ${CMAKE_INSTALL_FULL_LIBEXECDIR})
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/tree/dials.json DESTINATION lib/theia/tree.d)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/tree/dials.conf DESTINATION lib/tmpfiles.d)
endif()
