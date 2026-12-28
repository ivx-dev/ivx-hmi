# ivx-audiod, its test fixture, and the library both and the System UI use.
# Built through //audiod:audiod, which gives AUDIO, IVI_CORE, YAML_ROOT and
# PIPEWIRE_ROOT; without them this builds with the target's own SDK:
#   cmake -S audiod -B DIR -G Ninja && cmake --build DIR && cmake --install DIR
cmake_minimum_required(VERSION 3.25)
project(ivx_audiod LANGUAGES CXX)
find_package(Qt6 6.12 REQUIRED COMPONENTS Core)
qt_standard_project_setup(REQUIRES 6.12)
if(NOT CMAKE_BUILD_RPATH)  # Bazel's tests need theirs; nothing that is installed has one
    set(CMAKE_SKIP_RPATH ON)
endif()

add_library(audiod STATIC AudioService.cpp AudioService.h CaptureService.cpp CaptureService.h Port.cpp Port.h Wire.cpp Wire.h)
target_include_directories(audiod PUBLIC . ../audio ../ivi-core ../log)
if(AUDIO)
    target_link_libraries(audiod PUBLIC "${IVI_CORE}" "${YAML_ROOT}/usr/lib/x86_64-linux-gnu/libyaml.a" "${AUDIO}"
        "${PIPEWIRE_ROOT}/usr/lib/x86_64-linux-gnu/libpipewire-0.3.so.0" Qt6::Core)
else()
    if(PROJECT_IS_TOP_LEVEL)  # else whoever includes this brings both
        add_subdirectory(../audio audio)
        add_subdirectory(../ivi-core ivi-core)
    endif()
    target_link_libraries(audiod PUBLIC ivi-core audio Qt6::Core)
endif()

# The port for plugins that are Theia nodes: with Theia's runtime, from Bazel as
# AUDIO_NODE, or the target's own (IVX_THEIA). Else the socket is the only port.
if(IVX_THEIA)
    add_subdirectory(node)
    set(AUDIO_NODE audio_node)
endif()
if(AUDIO_NODE)
    target_sources(audiod PRIVATE NodePort.cpp NodePort.h node/AudioNode.h)
    target_link_libraries(audiod PUBLIC "${AUDIO_NODE}")
    target_compile_definitions(audiod PUBLIC IVX_AUDIO_NODE IVX_LOG_THEIA)  # IVX_LOG_THEIA: log/IvxLog.h, Theia's logger
endif()

qt_add_executable(ivx-audiod main.cpp)
target_link_libraries(ivx-audiod PRIVATE audiod)
qt_add_executable(ivx-audiod-fixture fixture.cpp)
target_link_libraries(ivx-audiod-fixture PRIVATE audiod)

add_executable(ivx-audiod-client client.cpp)

include(GNUInstallDirs)
install(TARGETS ivx-audiod RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")  # never the fixture, nor the client
