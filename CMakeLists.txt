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

# The navigation service (plugins/navigation, plugin 20, ivx s-fd30baf8 INF-WP04): the service alone, of stand-ins, no
# view. OFF: no image takes it; it is built and tested with Bazel only (plugins/navigation/README.md), so ON is refused
# until the owner's choices (its map, provider and position) and an image's build have it.
option(IVX_NAVIGATION "Install the navigation service (plugins/navigation)" OFF)
if(IVX_NAVIGATION)
    message(FATAL_ERROR "IVX_NAVIGATION: the navigation service is in no image yet; it is built with Bazel (plugins/navigation/README.md)")
endif()

# The simple climate (plugins/hvac). OFF where a climate of its own has its name and its folders.
option(IVX_HVAC "Install the simple climate's plugin (plugins/hvac)" ON)

# The person's Google account (plugins/google). OFF until the image's recipe has its package.
option(IVX_GOOGLE "Install the person's Google account's plugin (plugins/google)" OFF)

# Nina Qt (nina-qt/, moved from nina-car with its history): her car window only (NINA_QT_CAR), with its tests,
# while it is joined to IVI Core's loader and page host. OFF: the image builds nina-qt/qt by itself. Needs Qt Protobuf/Grpc.
option(IVX_NINA_QT "Build Nina Qt's car window (nina-qt/qt) and its tests" OFF)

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
    if(IVX_HVAC)
        add_subdirectory(plugins/hvac)
    endif()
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
