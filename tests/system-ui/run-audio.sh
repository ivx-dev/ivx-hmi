#!/bin/sh
# Offscreen, empty environment, the binary's own RUNPATH as the library path.
set -eu
runpath() { readelf -d "$1" | sed -n 's/.*Library runpath: \[\(.*\)\]/\1/p'; }
libs=$(runpath "$1")
fonts=${libs##*:}/../../share/fonts/truetype/dejavu
exec timeout 60 env -i HOME="$TEST_TMPDIR" XDG_CACHE_HOME="$TEST_TMPDIR" LC_ALL=C.UTF-8 \
    LD_LIBRARY_PATH="$libs" QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
    QT_QPA_FONTDIR="$fonts" TEST_TMPDIR="$TEST_TMPDIR" OUT="${TEST_UNDECLARED_OUTPUTS_DIR:-}" \
    "$1" "$PWD/$2" "$PWD/$3" "$PWD/$4/manifest.json" "$PWD/$5" "$PWD/$6" "$PWD/$7/manifest.json"
