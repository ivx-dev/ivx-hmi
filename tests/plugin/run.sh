#!/bin/sh
# run.sh BINARY [FILE...]: offscreen, empty environment, the binary's own RUNPATH.
# Unix socket paths are short, so the sockets get a directory of their own.
set -eu
libs=$(readelf -d "$1" | sed -n 's/.*Library runpath: \[\(.*\)\]/\1/p')
# PipeWire's modules from the same pinned packages as its library, never the host's,
# and a runtime directory with no daemon in it.
pw=$(echo "$libs" | tr ':' '\n' | grep pipewire || true)
run=$(mktemp -d /tmp/ivx-plugin.XXXXXX)
trap 'chmod -R u+w "$run"; rm -r "$run"' EXIT
binary=$PWD/$1
shift
for file; do
    shift
    case $file in /*) ;; *) file=$PWD/$file ;; esac
    set -- "$@" "$file"
done
timeout "${DRIVE_SECONDS:-170}" env -i HOME="$TEST_TMPDIR" XDG_CACHE_HOME="$TEST_TMPDIR" LC_ALL=C.UTF-8 LD_LIBRARY_PATH="$libs" \
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_QPA_FONTDIR="${libs##*:}/../../share/fonts/truetype/dejavu" \
    PIPEWIRE_MODULE_DIR="$pw/pipewire-0.3" SPA_PLUGIN_DIR="$pw/spa-0.2" \
    PIPEWIRE_CONFIG_DIR="$pw/../../share/pipewire" PIPEWIRE_RUNTIME_DIR="$run" \
    TEST_TMPDIR="$TEST_TMPDIR" RUN="$run" DRIVE="${DRIVE:-}" JUDGE="${JUDGE:-}" OUT="${TEST_UNDECLARED_OUTPUTS_DIR:-}" "$binary" "$@"
