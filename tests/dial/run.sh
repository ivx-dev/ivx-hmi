#!/bin/sh
# run.sh <dial_host> <libradio-app.so> <scaffold> <radio-backend> [--shortcut | --presenter <presenter>]
# With --shortcut the host must fail, and at the check of the acknowledged
# request: any other failure is not the control's.
set -eu
: "${TEST_TMPDIR:=$(mktemp -d)}"
# run.sh <dial_host> --lines: the host by itself, on this stdin and stdout, for as long as they are open.
libs=$(readelf -d "$1" | sed -n 's/.*Library runpath: \[\(.*\)\]/\1/p')
host() {
    ${LIMIT-timeout 30} env -i HOME="$TEST_TMPDIR" XDG_CACHE_HOME="$TEST_TMPDIR" LC_ALL=C.UTF-8 LD_LIBRARY_PATH="$libs" \
        QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$@"
}
if [ "${2:-}" = --lines ]; then
    LIMIT= host "$1" --lines
    exit
fi
if [ "${5:-}" = --presenter ]; then
    host "$1" "$PWD/$2" "$3/manifest.json" "$PWD/$4" --presenter "$PWD/$6"
    exit
fi
if [ "${5:-}" != --shortcut ]; then
    host "$1" "$PWD/$2" "$3/manifest.json" "$PWD/$4"
    exit
fi
rc=0
host "$1" "$PWD/$2" "$3/manifest.json" "$PWD/$4" --shortcut > "$TEST_TMPDIR/out" 2>&1 || rc=$?
cat "$TEST_TMPDIR/out"
[ "$rc" = 1 ] || { echo "the shortcut was not caught (exit $rc)" >&2; exit 1; }
grep -q 'FAIL check:.* stays("100.9 MHz") (shown: 101.1 MHz)' "$TEST_TMPDIR/out"
echo "PASS a presenter that shows the requested frequency at once is caught"
