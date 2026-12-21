#!/bin/sh
set -eu
libs=$(readelf -d "$1" | sed -n 's/.*Library runpath: \[\(.*\)\]/\1/p')
exec timeout 20 env -i HOME="$TEST_TMPDIR" XDG_CACHE_HOME="$TEST_TMPDIR" LC_ALL=C.UTF-8 LD_LIBRARY_PATH="$libs" \
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
    "$1" "$PWD/$2" "$PWD/$3/manifest.json" "$PWD/$4" "$PWD/$5/manifest.json" "$PWD/$6" "$PWD/$7/manifest.json" \
    "$PWD/$8" "$PWD/$9" "$PWD/${10}"
