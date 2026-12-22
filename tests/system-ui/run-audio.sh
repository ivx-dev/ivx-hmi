#!/bin/sh
# Offscreen, empty environment, the binary's own RUNPATH as the library path.
set -eu
runpath() { readelf -d "$1" | sed -n 's/.*Library runpath: \[\(.*\)\]/\1/p'; }
libs=$(runpath "$1")
fonts=${libs##*:}/../../share/fonts/truetype/dejavu
# PipeWire's modules and plugins from the same pinned packages as its library
# (never the host's), and a runtime dir with no daemon in it.
pw=$(cut -d' ' -f2 "$8")/usr
exec timeout 60 env -i HOME="$TEST_TMPDIR" XDG_CACHE_HOME="$TEST_TMPDIR" LC_ALL=C.UTF-8 \
    LD_LIBRARY_PATH="$libs" QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
    QT_QPA_FONTDIR="$fonts" TEST_TMPDIR="$TEST_TMPDIR" OUT="${TEST_UNDECLARED_OUTPUTS_DIR:-}" \
    PIPEWIRE_MODULE_DIR="$pw/lib/x86_64-linux-gnu/pipewire-0.3" SPA_PLUGIN_DIR="$pw/lib/x86_64-linux-gnu/spa-0.2" \
    PIPEWIRE_CONFIG_DIR="$pw/share/pipewire" PIPEWIRE_RUNTIME_DIR="$TEST_TMPDIR" \
    "$1" "$PWD/$2" "$PWD/$3" "$PWD/$4/manifest.json" "$PWD/$5" "$PWD/$6" "$PWD/$7/manifest.json"
