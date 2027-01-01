#!/bin/sh
# Offscreen, empty environment, the binary's own RUNPATH as the library path.
set -eu
runpath() { readelf -d "$1" | sed -n 's/.*Library runpath: \[\(.*\)\]/\1/p'; }
libs=$(runpath "$1")
fonts=${libs##*:}/../../share/fonts/truetype/dejavu
# Fontconfig reads the host's /etc/fonts unless told otherwise, and there a missing family falls back to whatever the host has:
# the pinned sysroot's rules (hinting and the rest, as on Ubuntu), only the fonts named here, and its cache in the test's folder.
fc="$TEST_TMPDIR/fontconfig"
mkdir -p "$fc"
printf '<fontconfig><include>%s</include><dir>%s</dir><cachedir>%s</cachedir></fontconfig>\n' "${libs##*:}/../../../etc/fonts/conf.d" "$fonts" "$fc/cache" >"$fc/fonts.conf"
# PipeWire's modules and plugins from the same pinned packages as its library
# (never the host's), and a runtime dir with no daemon in it.
pw=$(cut -d' ' -f2 "$8")/usr
exec timeout 60 env -i HOME="$TEST_TMPDIR" XDG_CACHE_HOME="$TEST_TMPDIR" LC_ALL=C.UTF-8 \
    LD_LIBRARY_PATH="$libs" QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
    QT_QPA_FONTDIR="$fonts" FONTCONFIG_FILE="$fc/fonts.conf" TEST_TMPDIR="$TEST_TMPDIR" OUT="${TEST_UNDECLARED_OUTPUTS_DIR:-}" \
    PIPEWIRE_MODULE_DIR="$pw/lib/x86_64-linux-gnu/pipewire-0.3" SPA_PLUGIN_DIR="$pw/lib/x86_64-linux-gnu/spa-0.2" \
    PIPEWIRE_CONFIG_DIR="$pw/share/pipewire" PIPEWIRE_RUNTIME_DIR="$TEST_TMPDIR" \
    "$1" "$PWD/$2" "$PWD/$3" "$PWD/$4/manifest.json" "$PWD/$5" "$PWD/$6" "$PWD/$7/manifest.json"
