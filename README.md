# ivx-hmi

The M0 host builds native C++ and Qt Quick components for the IVX cockpit.
Use the Bazel wrapper on Linux x86-64. The first build fetches the locked
sources, Qt SDK and compiler.

## Feature lifecycle and platform supervision

The target has two levels of supervision. The platform starts IVI Core
and the functional service independently. Core owns the app and backend
for the lifetime of a single feature instance.

| Component | Execution boundary | Lifecycle owner |
|---|---|---|
| IVI Core | Host process | Theia supervisor or systemd |
| `libradio-app.so` | Trusted native Qt plugin inside Core | Core via `QPluginLoader` |
| `radio-backend` | Child process with its own address space | Core via `QProcess` in SITL |
| `radio-service` | Independent daemon owning tuner state and playback | Theia supervisor or systemd |

The two SITL hosts link [IVI Core](ivi-core/Registry.h) and stand in for
the supervised host executable. They exercise real backend children.
Platform units, automatic supervisor restart and the functional daemon
remain deployment work. L8 decides foreground and attention. AGL owns
native launch and surfaces. A visibility change alone need not close a feature.

### Run the lifecycle tests

```sh
scripts/bazel build --lockfile_mode=error //ivi-core:ivi-core //features/radio:radio
scripts/bazel test --lockfile_mode=error //tests/lifecycle:lifecycle_test
scripts/ci host
```

| Operation | State and ownership |
|---|---|
| `discover` | Register trusted, explicit app and backend paths once per ID. Check the [Qt interface](framework/Feature.h), identity, profile, host API, pinned contract digest and expected embedded manifest. |
| `initialize` | From Registered or Failed, check the caller's dependency inventory, take a fresh scoped projection and enter Starting. Launch the child and send the generated read scope. |
| Backend ready | Verify the child's identity and contract digest. Load the plugin and prepare its QML engine and component. Enter Ready. |
| `activate` | From Ready, create the panel with the projection and enter Active. The shell borrows the panel. Store a `QPointer` because a backend exit can invalidate it asynchronously. |
| `deactivate` | Enter Stopping, release panel and QML references, revoke the projection, release the plugin loader reference and close the child input. Ignore late replies. Return to Registered after child exit. |
| `setEnabled(false)` | Use the same teardown and end in Disabled. Enabling returns to Registered. |
| `remove` | Forget metadata only from Registered, Disabled or Failed. |

### Teardown and notifications

When a stop or failure begins, Core immediately enters Stopping. The
instance becomes unavailable and rejects new work. Existing panel pointers
are no longer usable. Core waits for the outermost callback to unwind
before queuing destruction, even if a direct signal handler processes Qt
events recursively. Child exit cannot complete teardown before the panel,
engine and projection are released. Wait for Registered, Disabled or Failed
before removing the entry or attempting a fresh start.

The shell subscribes to `Registry::changed` and reads `ids()`, `state(id)`
and `available(id)` initially and on each notification. The registry queues
and coalesces invalidations for membership, lifecycle and model changes.
Several updates in one event loop turn may produce one notification of
the latest state. An active panel can lose and regain data without a
lifecycle transition. Model bindings use `SnapshotModel::changed` directly.

### Snapshot ordering

A scoped provider stream orders successful and negative observations
together. Both require a strictly increasing sequence, a nonzero,
nondecreasing revision, an observation at or after the freshness floor
and a validity window covering the current time. Ignore foreign, stale,
future, expired and replayed replies without moving the stream forward.

A fresh negative reply consumes its sequence and revision, advances the
floor to its observation time and clears availability. Its payload cannot
replace a known value. A later successful observation at the same revision
must still agree with any known value for that revision. `accept()` returns
true only for a published value. Local loss immediately invalidates the
model and advances the floor to local time. Revocation is permanent for
the instance.

### Fault and retry policy in SITL

Core allows three seconds for backend readiness. During teardown it gives the child
500 ms to drain before forcing termination. A failed handshake, backend
exit or QML error revokes that instance and leaves a diagnostic in Failed.
Retry is explicit and requires a fresh projection, child and pipe. Core
discards outstanding replies on teardown. A native plugin crash can still terminate Core.
Platform supervision owns Core recovery. The manifest declares permission
requests. Production admission, runtime grants and sandboxing remain open.

[Lifecycle SITL](tests/lifecycle/main.cpp) loads Radio and Receiver as two
generated plugins sharing one Radio provider contract. It kills Receiver's
managed backend and checks that Radio's original process still delivers a
fresh observation. It also checks missing dependencies, a mismatched child,
a missing QML import, cancellation while starting, an outstanding reply,
a suspended child and clean retry.

The [generated stub](tools/feature/templates/Stub.cpp.in) reads a scoped
`ReadRadio` and loops back matching `RadioSnapshot` samples injected by the
C++ driver. It uses generated nanopb codecs and private stdin/stdout pipes.
The first reply identifies the backend and contract. Each data line carries
one base64-encoded protobuf message. This framing is a SITL choice. Production
IPC, restart coordination, WASM and Metis LLP composition remain open.

Neptune 3 separates [running and active state](https://github.com/qtproject/qt-apps-neptune3-ui/blob/995eb2c822b82eba8849fcd6dc7de465a7ca72f3/imports_system/system/models/application/ApplicationInfo.qml#L48-L74)
and handles [application exits](https://github.com/qtproject/qt-apps-neptune3-ui/blob/995eb2c822b82eba8849fcd6dc7de465a7ca72f3/imports_system/system/models/application/ApplicationModel.qml#L448-L507)
through Qt Application Manager. IVX uses these as lifecycle references.
Core manages only feature children.

## Verify the independent Theia Radio read

```sh
scripts/bazel build //features/radio:scaffold
scripts/bazel build //features/radio:radio
scripts/bazel test --lockfile_mode=error //tests/feature:feature_test
```

A test driver starts one provider fixture and sends a generated
`ReadRadio` to the integration workspace's simulated Radio through a Theia
local mailbox. The driver injects the returned `RadioSnapshot` into the
backend child. Its response feeds the read-only Qt model. The host loads
the trusted plugin and creates its panel offscreen. The authored panel displays 100.9 MHz and clears on loss,
expiry or revocation. After feature teardown, the same provider answers a
second read with its original service epoch and provider session.

| Output under `bazel-bin/features/radio/` | Ownership |
|---|---|
| `libradio-app.so` | Native Qt frontend with embedded QML and metadata |
| `radio-backend` | Native executable stub launched by Core |
| `scaffold/radio-app/` | Generated plugin entry and default panel |
| `scaffold/radio-backend/` | Child source, host projection and checked nanopb types |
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

To show a feature in the System UI, add the `ui` descriptor (launcher entry and
presentations) and an optional `card` QML file; see [system-ui](system-ui/README.md).

## System UI and L8 Experience

[`system-ui`](system-ui/README.md) is the persistent 1280×400 System UI (L7).
[`experience`](experience/README.md) is the first executable L8: a Qt-free,
deterministic reference behind the experience boundary. Launcher selections
are L8 intents. L7 executes L8's decisions through Core and acknowledges them.

`scripts/ci host` runs the generator, Core lifecycle, Theia read,
L8 contract, System UI scenario and original window tests. See `reports/` for the logs, manifest and artifact hashes.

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
