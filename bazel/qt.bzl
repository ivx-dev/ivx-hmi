"""Build a Qt CMake project under Bazel using the IVX toolchain and sysroot."""

# By Label, ivx-hmi's wherever qt_build is called (a plugin of a repository of its own, for its tests: tests/node-plugin).
_QT = Label("@qt//:PREFIX")
_SYSROOT = Label("@noble_sysroot//:ROOT")
_CMAKE = Label("@cmake//:bin/cmake")
_CMAKE_ALL = Label("@cmake//:all")
_NINJA = Label("@ninja")

def qt_build(name, srcs, outs, args = "", project = "CMakeLists.txt", visibility = None, testonly = None):
    native.genrule(
        name = name,
        srcs = [project] + srcs,
        visibility = visibility,
        testonly = testonly,
        outs = outs,
        cmd = """
            set -eu
            top=$$PWD
            qt=$$(cat $(execpath {qt}))
            root=$$(cut -d' ' -f2 $(execpath {sysroot}))
            lib=$$root/usr/lib/x86_64-linux-gnu
            src=$$top/$$(dirname $(execpath {project}))
            build=$$top/$(RULEDIR)/{name}.cmake
            $(execpath {cmake}) -S $$src -B $$build -G Ninja \\
                -DCMAKE_MAKE_PROGRAM=$$top/$(execpath {ninja}) \\
                -DCMAKE_CXX_COMPILER=$$top/$(CC) \\
                -DCMAKE_CXX_STANDARD_LIBRARIES='-l:libstdc++.a -lm' \\
                -DCMAKE_EXE_LINKER_FLAGS="-shared-libgcc -Wl,-rpath-link,$$lib -Wl,-rpath-link,$$qt/lib" \\
                -DCMAKE_MODULE_LINKER_FLAGS="-shared-libgcc" {args} -DCMAKE_BUILD_TYPE=Release \\
                -DCMAKE_PREFIX_PATH=$$qt \\
                -DCMAKE_LIBRARY_PATH=$$lib \\
                -DCMAKE_INCLUDE_PATH=$$root/usr/include \\
                -DCMAKE_BUILD_RPATH="$$qt/lib;$$lib" > $$build.configure.log 2>&1 || {{ cat $$build.configure.log; exit 1; }}
            $(execpath {cmake}) --build $$build > $$build.build.log 2>&1 || {{ cat $$build.build.log; exit 1; }}
            for output in $(OUTS); do cp "$$build/$$(basename "$$output")" "$$output"; done
        """.format(name = name, args = args, project = project, qt = _QT, sysroot = _SYSROOT, cmake = _CMAKE, ninja = _NINJA),
        toolchains = ["@bazel_tools//tools/cpp:current_cc_toolchain"],
        tools = [
            "@bazel_tools//tools/cpp:current_cc_toolchain",
            _CMAKE_ALL,
            _CMAKE,
            _NINJA,
            _SYSROOT,
            _QT,
        ],
    )
