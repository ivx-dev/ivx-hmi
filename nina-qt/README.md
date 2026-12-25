# Nina Qt

Nina's own Qt view: her desktop window (her profiles, as Nina Live has them) and her car window (`nina-car`, the
right panel of ivx's System UI). Moved here from ivx-dev/nina-car on 24 Dec 2026 with its history (`qt/` and
`assets/`, from nina-car main 762a7e3); nina-car keeps her core (`core/`). Next, after the presentation: built with
Bazel and with IVI Core's own loader and page host, which take the place of `qt/src/pagehost.*`, `qt/qml/CarCard.qml`
and `qt/qml/CarPage.qml`.

The image builds `nina-qt/qt` alone (meta-ivx, package `ivx-nina-view`), and so does the check of a push
(`.github/workflows/nina-qt.yml`). In ivx-hmi's own build her car window and its tests come with one switch, OFF by default:

    cmake -S . -B build -DIVX_NINA_QT=ON [-DFSTTM_LIVE_DIR=PATH/fsttm-live]
    cmake --build build && ctest --test-dir build/nina-qt/qt

Alone, as before (`qt/README.md`; its paths are from this folder): `cmake -S qt -B qt/build ...`.
