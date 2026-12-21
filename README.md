# ivx-hmi

The M0 host builds native C++ and Qt Quick components for the IVX cockpit.
Use the Bazel wrapper on Linux x86-64. The first build fetches the locked
sources, Qt SDK and compiler.

## Run the IVI Core lifecycle tests

```sh
scripts/bazel build --lockfile_mode=error //ivi-core:ivi-core
scripts/bazel test --lockfile_mode=error //tests/lifecycle:lifecycle_test
scripts/ci host
```

[IVI Core](ivi-core/Registry.h) owns one registry on the host's Qt thread.
The shell supplies explicit paths to trusted SITL artifacts and their expected
build manifests. Discovery checks the [Qt interface](framework/Feature.h),
feature identity, profile, host API, pinned contract digest and embedded
manifest before loading code. The manifest records a permission request.
Package admission, UCM transactions and runtime grants remain separate.

| Operation | State and ownership |
|---|---|
| `discover` | Registers metadata once per ID. An incompatible artifact or duplicate leaves the registry unchanged. |
| `initialize` | From Registered or Failed, load the native plugin with `QPluginLoader`, take ownership of the supplied model and prepare a per-feature QML engine and component. Success enters Ready. |
| `activate` | From Ready, create a panel and enter Active. The shell borrows the item while active. L8 decides foreground and attention. AGL owns native launch and surfaces. |
| `deactivate` | Destroy the panel and return to Ready. The scoped model survives. |
| `setEnabled(false)` | Destroy the panel and engine, revoke the model and release the loader reference. Enabling returns to Registered and requires a fresh model. |
| `remove` | Release the entry and its state. The ID can be registered again. |

On load, QML initialization or panel creation failure, Core releases that
entry's resources and retains its error for inspection. The host can retry
or remove it. Data availability is independent of panel activation. The
read-only model can expire while a panel remains active. Stub observations
and expiry use the same steady clock. An equal stream sequence cannot renew
a deadline or restore expired data.

[Lifecycle SITL](tests/lifecycle/main.cpp) loads Radio and Receiver as two
independently generated Qt plugins sharing **one Radio provider contract**.
A stub supplies typed samples. A third fixture lacks a QML dependency.
The test checks the failure, a retry with a missing model corrected, and
continued Radio updates after terminating a separate test host running
Receiver. The child process exists only in this test. Native plugins within
one process share its privileges and crash boundary. Separate QML engines
cannot contain a native crash or hang. Production process isolation, WASM
and Metis LLP composition are outside this slice.

Neptune 3 separates [running and active state](https://github.com/qtproject/qt-apps-neptune3-ui/blob/995eb2c822b82eba8849fcd6dc7de465a7ca72f3/imports_system/system/models/application/ApplicationInfo.qml#L48-L74)
and handles [application exits](https://github.com/qtproject/qt-apps-neptune3-ui/blob/995eb2c822b82eba8849fcd6dc7de465a7ca72f3/imports_system/system/models/application/ApplicationModel.qml#L448-L507)
through Qt Application Manager. These are lifecycle references. IVX keeps
process supervision outside this library.

## Verify the independent Theia Radio read

```sh
scripts/bazel build //features/radio:scaffold
scripts/bazel build //features/radio:radio
scripts/bazel test --lockfile_mode=error //tests/feature:feature_test
```

This test links the same Core and exercises a single read. A test driver sends a generated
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
synchronous call solely to check the local mailbox. The model uses the
fixture’s logical clock. The driver calls `expire()` when advancing time.
An interactive host still needs asynchronous delivery on the Qt thread.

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

The [UX draft](https://github.com/ivx-dev/ivx-docs/pull/12) supplies the
four-part reference. [Qt Interface Framework research](https://github.com/ivx-dev/ivx-docs/pull/13)
continues independently. This slice uses Qt Core plugins and the existing
Artheia model directly.

`scripts/ci host` runs the generator, Core lifecycle, Theia read and
original window tests. See `reports/` for the logs, manifest and artifact hashes.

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
