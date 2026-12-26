# Qt 6.12 Interface Framework / Neptune 3 Radio exploration

Status: exploratory, **not an implementation of IVX Radio**. No architecture decision is implied. Since this was written the WASM
form of a plugin is gone from IVI Core (26 December 2026): a plugin's process is a node of Theia's (`ivi-core/README.md`).

## Question
Can we reuse Qt Interface Framework's QFace-driven frontend and dynamic backend system for IVX feature APIs while retaining IVX's native Qt application host, native AGL compositor, Theia-owned functional service, WASM backend adaptation, and Metis LLP composition?

## Upstream references
- Neptune 3 source (qtproject/qt-apps-neptune3-ui, dev, 995eb2c822b82eba8849fcd6dc7de465a7ca72f3): src/remotesettings, src/drivedata, apps/com.pelagicore.tuner, parking-app-tutorial/chapter3-middleware.
- Qt 6.12: https://doc.qt.io/QtInterfaceFramework/
- Generator: https://doc.qt.io/QtInterfaceFramework/cmake-qt-ifcodegen-add-qml-module.html

## First minimal experiment
The proposed QFace file is deliberately **synthetic** and limited to read-only feature properties plus one tune request; it is not the authoritative IVX-API/Artheia contract. It tests *generation mechanics* only.

Run on a provisioned Linux Qt 6.12 host with **Qt6::InterfaceFramework and ifcodegen installed, together with the Qt QML developer tools**:

    cmake -S experiments/qtif-radio -B out/qtif-radio -G Ninja -DCMAKE_PREFIX_PATH=/path/to/qt6.12
    cmake --build out/qtif-radio --verbose

Expected targets: generated Qt IF QML frontend and simulator backend plugin. Record actual generator artifacts and compare with the committed Artheia contract before adopting any generated API.

## Environment status on 2026-12-21
The current ivx-hmi pinned Qt 6.12.0 archives include qtbase, qtdeclarative, Qt Wayland, Multimedia, SVG, shader tools and ICU; **Qt InterfaceFramework is not pinned or provisioned**. This checkout also has no Bazel build target for Qt IF. This experiment is a reviewed CMake source scaffold, NOT a successfully compiled prototype; no Qt IF CI pass is claimed.

Do not bypass M0's Bazel requirement: when the Qt IF dependency (version, hash, licensing, host generator and target libraries) is pinned, wrap the Qt CMake generation/build behind Bazel using the established toolchain pattern in tests/smoke.

## Required follow-on experiments
1. Generate and compile feature C++ and QML types against a pinned Qt IF 6.12; inspect ABI and generated-code ownership.
2. Generate simulation backend, verify backend discovery, missing backend and restart.
3. Implement a thin native QIfServiceInterface backend facade which calls a bounded WASM runtime/IPC adapter; the WASM module does **not** implement QIfServiceInterface or load as a Qt native plugin.
4. Connect an isolated native Qt radio-app host process to the generated feature API; AGL remains compositor, not Qt Application Manager.
5. Connect authoritative radio-service state, snapshots, request IDs, stale outcome handling and L8 applied binding; no direct QML tuning authority.
6. Connect separately managed Metis LLP radio composition via its director RPC ports. Its absence must not crash the GUI or global director.
7. Test a service crash, app host crash, WASM trap and Metis RPC gap, with no cross-feature crash propagation.
8. Compare generated Qt IDL with the canonical Artheia .art contract; evaluate projection/templates rather than maintaining independent definitions.
9. Record run evidence (commands, versions, screenshots/logs, PASS/FAIL/BLOCKED/NOT_RUN) and license review before adoption.

## Explicit non-goals
No adoption of Neptune's System UI/Wayland server, app store, radio tuning QML logic, independent package updater, Qt Remote Objects as a required transport, or Python/PySide runtime.
