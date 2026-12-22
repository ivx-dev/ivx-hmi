#!/bin/sh
# run.sh BINARY [FILE...]: offscreen, empty environment, the binary's own RUNPATH.
# Unix socket paths are short, so the sockets get a directory of their own.
set -eu
libs=$(readelf -d "$1" | sed -n 's/.*Library runpath: \[\(.*\)\]/\1/p')
run=$(mktemp -d /tmp/ivx-plugin.XXXXXX)
trap 'rm -r "$run"' EXIT
binary=$PWD/$1
shift
for file; do
    shift
    set -- "$@" "$PWD/$file"
done
timeout 55 env -i HOME="$TEST_TMPDIR" XDG_CACHE_HOME="$TEST_TMPDIR" LC_ALL=C.UTF-8 LD_LIBRARY_PATH="$libs" \
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_QPA_FONTDIR="${libs##*:}/../../share/fonts/truetype/dejavu" \
    TEST_TMPDIR="$TEST_TMPDIR" RUN="$run" OUT="${TEST_UNDECLARED_OUTPUTS_DIR:-}" "$binary" "$@"
