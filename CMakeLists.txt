# ivx-hmi's CMake entry point: the image's recipe and the SDK build the System
# UI and what it links with the target's own compiler and libraries (Qt,
# PipeWire, libyaml, Wayland by pkg-config). No network. Bazel keeps its own
# path (MODULE.bazel), which also builds each directory's CMakeLists.txt alone.
#
#   cmake -S . -B build && cmake --build build && cmake --install build
#
# Installs /usr/bin/ivx-system-ui (and ivx-audiod, from audiod/). The SITL
# radio feature (ivx's generated wire library and the Radio scaffold) is not
# part of this build: the shipped shell starts with no feature apps.
cmake_minimum_required(VERSION 3.25)
project(ivx_hmi LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# No library search path in anything installed: the loader's own is the target's.
# CMake would write one with the build machine's folders and an empty element,
# which means the current directory.
set(CMAKE_SKIP_RPATH ON)

# Our programs as Theia nodes, for plugins that are nodes. Needs TheiaNode (meta-ivx's
# recipe theia-node), Artheia and nanopb.
option(IVX_THEIA "Build the ports for plugins that are Theia nodes" OFF)
if(IVX_THEIA)
    find_package(TheiaNode CONFIG REQUIRED)
endif()

# The left pane (IVX-HMI 20.11a) under Experience's rules. Needs metis' runtime (meta-ivx's recipe metis-rt).
option(IVX_PANE_RULES "Let the rules decide of the left pane" OFF)

# The active profile's node (plugins/profile, ivx s-fd30baf8) and the plugins that follow it. OFF: no image takes it;
# it is built and tested with Bazel only (plugins/profile/README.md), so ON is refused until an image's build has it.
option(IVX_PROFILES "Install the active profile's node (plugins/profile)" OFF)
if(IVX_PROFILES)
    message(FATAL_ERROR "IVX_PROFILES: the active profile's node is in no image yet; it is built with Bazel (plugins/profile/README.md)")
endif()

# The person's Google account (plugins/google). OFF until the image's recipe has its package.
option(IVX_GOOGLE "Install the person's Google account's plugin (plugins/google)" OFF)

# Nina Qt (nina-qt/, moved from nina-car with its history): her car window only (NINA_QT_CAR), with its tests,
# while it is joined to IVI Core's loader and page host. OFF: the image builds nina-qt/qt by itself. Needs Qt Protobuf/Grpc.
option(IVX_NINA_QT "Build Nina Qt's car window (nina-qt/qt) and its tests" OFF)

# One plugin alone, for its own repository's release (ivx-skills sdk/GUIDE.md): its folder under plugins/ and what
# every plugin shares, with the published SDK (ivx-sdk), which has no System UI's libraries. Nothing else of this tree.
set(IVX_PLUGIN_ALONE "" CACHE STRING "Build only the plugin in plugins/<this folder>, for its release")
if(IVX_PLUGIN_ALONE)
    if(NOT EXISTS ${CMAKE_SOURCE_DIR}/plugins/${IVX_PLUGIN_ALONE}/CMakeLists.txt OR IVX_PLUGIN_ALONE MATCHES "/|^common$|^\\.")
        message(FATAL_ERROR "IVX_PLUGIN_ALONE: plugins/${IVX_PLUGIN_ALONE} is no plugin of this tree")
    endif()
    if(NOT IVX_THEIA)
        message(FATAL_ERROR "IVX_PLUGIN_ALONE: a plugin is a Theia node: -DIVX_THEIA=ON")
    endif()
    if(NOT CMAKE_INSTALL_PREFIX STREQUAL "/usr")  # its tree file names where the supervisor starts it: the car's /usr/libexec
        message(FATAL_ERROR "IVX_PLUGIN_ALONE: a plugin goes into the car's /usr: -DCMAKE_INSTALL_PREFIX=/usr, not ${CMAKE_INSTALL_PREFIX}")
    endif()
    find_package(Qt6 6.12 REQUIRED COMPONENTS Core)
    include(GNUInstallDirs)
    add_subdirectory(plugins/common)
    # A plugin that asks the audio service (USES ivxaudio) needs its messages; nothing else of audiod is built.
    file(READ ${CMAKE_SOURCE_DIR}/plugins/${IVX_PLUGIN_ALONE}/CMakeLists.txt own)
    if(own MATCHES "USES[^)]*ivxaudio")
        add_subdirectory(audiod/node ${CMAKE_BINARY_DIR}/audiod-node EXCLUDE_FROM_ALL)
    endif()
    add_subdirectory(plugins/${IVX_PLUGIN_ALONE})
    return()
endif()

add_subdirectory(experience)
add_subdirectory(audio)      # ivx-plugin's
add_subdirectory(audiod)     # ivx-plugin's
add_subdirectory(ivi-core)   # ivx-plugin's
if(IVX_THEIA)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Core)
    add_subdirectory(plugins/common)
    add_subdirectory(dials)
    add_subdirectory(plugins/screen)
    add_subdirectory(keyboard)
    add_subdirectory(ivi-core/node)
    include(GNUInstallDirs)
    add_subdirectory(plugins/web_radio)
    add_subdirectory(plugins/weather)
    add_subdirectory(plugins/feeds)
    add_subdirectory(plugins/narration)
    add_subdirectory(plugins/agenda)
    add_subdirectory(plugins/timers)
    add_subdirectory(plugins/settings)
    add_subdirectory(plugins/videos)
    if(IVX_GOOGLE)
        add_subdirectory(plugins/google)
    endif()
endif()
# Plugins whose panels are pages (ivi-core/web), where the target has Qt WebEngine.
find_package(Qt6 6.12 QUIET OPTIONAL_COMPONENTS WebEngineQuick)
if(TARGET Qt6::WebEngineQuick)
    add_subdirectory(ivi-core/web)
endif()
# The marketplace's program (market/README.md). OFF until the image's recipe packages it.
option(IVX_MARKET "Build and install ivx-plugind and its units" OFF)
if(IVX_MARKET)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Network)
    add_subdirectory(market)
endif()
add_subdirectory(system-ui)
if(IVX_NINA_QT)
    block() # her tests run in the build tree, so a search path there; installed, only her own ($ORIGIN, her
            # module's folder on the target: nina-qt/qt/CMakeLists.txt), never the build machine's
        set(CMAKE_SKIP_RPATH OFF)
        set(NINA_QT_CAR ON) # this build only: option() keeps a variable that is set (CMP0077), the cache is left as it is
        add_subdirectory(nina-qt/qt)
    endblock()
endif()
