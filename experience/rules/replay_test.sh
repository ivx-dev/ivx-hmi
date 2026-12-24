#!/bin/sh
# replay_test.sh REPLAY IMAGE DIFFERENCES TEST...: each test of the reference is run and recorded, and the rules are
# asked the same. What differs is held as it is in differences.txt: one more, one fewer or another number fails.
set -eu
replay=$1 image=$2 held=$3
shift 3
for test; do
    EXPERIENCE_CASES=$TEST_TMPDIR/${test##*/}.cases "$test" > "$TEST_TMPDIR/log" || { cat "$TEST_TMPDIR/log"; exit 1; }
done
"$replay" "$image" "$TEST_TMPDIR"/*.cases > "$TEST_TMPDIR/said" || { cat "$TEST_TMPDIR/said"; exit 1; }
cat "$TEST_TMPDIR/said"
grep '^ *[0-9]* times: ' "$TEST_TMPDIR/said" > "$TEST_TMPDIR/differences" || true
grep -v '^#' "$held" | diff - "$TEST_TMPDIR/differences" ||
    { echo "FAIL the rules differ from the reference otherwise than differences.txt says (<: held, >: now)"; exit 1; }
echo "PASS the rules answer as the reference, but for what differences.txt holds"
