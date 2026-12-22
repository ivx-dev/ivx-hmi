#!/bin/sh
# aud-graph-check refuses an --out it cannot write to, before it touches any
# graph: run-graph-check.sh <graph_check> <pipewire ROOT> <sysroot ROOT>
set -eu
bin=$1
libs=$(cut -d' ' -f2 "$2")/usr/lib/x86_64-linux-gnu:$(cut -d' ' -f2 "$3")/usr/lib/x86_64-linux-gnu
err=$TEST_TMPDIR/err
refused() {  # <what> <arguments...>
    what=$1; shift
    rc=0
    LD_LIBRARY_PATH=$libs "$bin" "$@" 2> "$err" || rc=$?
    if [ "$rc" -ne 2 ] || ! grep -q -e '--out' "$err"; then
        echo "Failed: $what: exit $rc, stderr: $(cat "$err")" >&2
        exit 1
    fi
    echo "PASS $what: exit 2, $(cat "$err")"
}
refused "a folder that does not exist" --out "$TEST_TMPDIR/none"
refused "the same with --hook-check" --hook-check --out "$TEST_TMPDIR/none"
refused "--out without a folder" --out
[ ! -e "$TEST_TMPDIR/none" ]
