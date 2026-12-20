# ivx-hmi

Qt/QML cockpit, Neptune-derived components, templates and native application UIs.

## M0: native C++/QML host smoke

`tests/smoke` is the first native application (IVX-IMP M0-AC01, IMP-WP05):
- a C++ `main` starts a Qt Quick QML module (`IVX.Smoke`);
- it sets one value from C++ and reports what the QML window shows.

There is no Python, PyQt or PySide anywhere.

```sh
scripts/ci host          # bazel test //... and evidence in reports/
```

Bazel is the entry point (M0-AC02). The pinned inputs are:

| Input | Pin |
|---|---|
| Compiler | The AGL 22.0.1 toolchain from [ivx-toolchain](https://github.com/ivx-dev/ivx-toolchain): GCC 15.3.0, glibc 2.43 |
| Qt 6.12.0 | qtbase, qtdeclarative, qtsvg, qtwayland, qtshadertools, qtmultimedia (with Qt's FFmpeg) and ICU, from Qt's installer repository. Each archive was checked against Qt's published SHA-1 and is pinned by SHA-256 in `bazel/qt_archives.bzl`. |
| System libraries | The libraries Qt links against and loads (GL dispatch, X11/xcb, xkbcommon, fontconfig, freetype, glib, dbus and their dependencies): Ubuntu 24.04 packages at one snapshot.ubuntu.com date, pinned by SHA-256 in `bazel/sysroot_packages.bzl`. `tools/resolve_sysroot.sh` regenerates the list. The GPU driver stack is left out. |
| CMake, Ninja | CMake 3.31.1 (Qt 6.12 needs ≥ 3.25) and Ninja 1.12.1, the archives rules_foreign_cc 0.14.0 uses |

Qt's CMake integration (`qt_add_qml_module`) needs Qt's own tools, so a
genrule runs CMake with the compiler Bazel resolves.

The test runs the binary with an empty environment, offscreen, using Qt
Quick's software renderer. It checks:
- the output;
- that every `.comment` entry is GCC 15.3.0;
- that the interpreter is the SDK's loader;
- that every library initialised at run time comes from the SDK, Qt or the
  sysroot (an `LD_DEBUG` trace, so Qt plugins loaded with `dlopen` count).

## Limits
- Binaries carry absolute paths into Bazel's output base (loader, RUNPATH), so
  they run on the machine that built them.
- They are launched with `LD_LIBRARY_PATH` set to that RUNPATH. Qt's libraries
  carry their own RUNPATH, so without it their dependencies would come from
  the host.
- Qt's build tools (moc, qmlcachegen, ...) are RHEL 9 binaries. They run on
  the host's glibc (≥ 2.34) and the host's glib and zstd.
- This is a host smoke test. It is not evidence for the target image (BitBake,
  meta-qt6) or for the display, input or GPU paths.
