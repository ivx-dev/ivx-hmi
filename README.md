# ivx-hmi

The M0 host builds native C++ and Qt Quick components for the IVX cockpit.
Use the Bazel wrapper on Linux x86-64. The first build fetches the locked
sources, Qt SDK and compiler.

## Generate and exercise the Radio feature

```sh
scripts/bazel build //features/radio:scaffold
scripts/bazel build //features/radio:radio
scripts/bazel test --lockfile_mode=error //tests/feature:feature_test
scripts/ci host
```

The example exercises a single read. A test driver sends a generated
`ReadRadio` to the integration workspace's simulated Radio through a Theia
local mailbox. The scoped adapter publishes the returned `RadioSnapshot`
to a read-only Qt model. The host loads the trusted plugin and creates its
panel offscreen. The authored panel displays 100.9 MHz and clears on loss,
expiry or revocation.

| Output under `bazel-bin/features/radio/` | Ownership |
|---|---|
| `libradio-app.so` | Native Qt frontend with embedded QML and metadata |
| `scaffold/radio-app/` | Generated plugin entry and default panel |
| `scaffold/radio-backend/` | Typed snapshot adapter and checked nanopb headers |
| `scaffold/radio-service/impl/` | Artheia gen-fc handler and state seeds for the domain owner |
| `scaffold/manifest.json` | SITL feature identity, provider dependency, permission request, host API and descriptor digest |

The test links the existing provider fixture once. The service seed files
are available for inspection and future domain implementation. Keep authored
service handlers in the service repository. The test driver performs a
synchronous call solely to check the local mailbox. An interactive host
needs asynchronous delivery on the Qt thread and a shared monotonic clock.

## Add a feature

Use [Radio](features/radio/BUILD.bazel) as the example. Give each feature
its own Bazel package. Declare `ivx_feature` with the feature ID as `name`
and a [descriptor](features/radio/feature.json) selecting a provider
prototype, snapshot field and display unit. The optional `panel` selects
an authored QML file for the compiled plugin. It receives a `model` with
read-only `available` and `value` properties. Omitting it embeds the generated
panel. Bazel writes the scaffold to its output tree on every generation.

The initial template supports the NativeControls Shell's scoped Snapshot
route and a single uint32 field. Radio is the only matching provider in
the current model. Other shapes require a reviewed Artheia model and a
matching projection. The generator validates the route and field against
the generated graph and protobuf descriptor. Domain validation stays with
the service. The host must revoke the old model on a scope change.

[MODULE.bazel](MODULE.bazel) pins the integration workspace. Its source lock
selects the IVX-API model, Artheia and the native test fixture. A
[local Bazel patch](bazel/feature_inputs.patch) exposes those build inputs
and qualifies the nanopb overlay's protoc label for use from a dependent
module. The build reuses the integration contract checks and the generated
C types. Python runs only as host tooling and generator tests.

[Registry](framework/Registry.h) accepts an explicit trusted SITL library
and an expected manifest. It checks metadata before loading and rejects
duplicate feature IDs. The library shares host privileges. The manifest
describes requested access. Deployment verification, UCM, runtime grants,
L8 presentation decisions, input and hardware integration remain separate
work. The private Qt interface assumes a matched host and plugin build.

The [UX draft](https://github.com/ivx-dev/ivx-docs/pull/12) supplies the
four-part reference. [Qt Interface Framework research](https://github.com/ivx-dev/ivx-docs/pull/13)
continues independently. This slice uses Qt Core plugins and the existing
Artheia model directly.

`scripts/ci host` runs the generator, native plugin and original window
tests. See `reports/` for the logs, manifest and artifact hashes.

## M0: native C++/QML host smoke

`tests/smoke` is the first native application (IVX-IMP M0-AC01, IMP-WP05):
- a C++ `main` starts a Qt Quick QML module (`IVX.Smoke`);
- it sets one value from C++ and reports what the QML window shows.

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
