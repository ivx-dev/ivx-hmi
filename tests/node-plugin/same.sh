#!/bin/sh
# same.sh SUMS: the files under web/live/ beside SUMS are those it names, to the byte, and no others.
set -eu
sums=$(realpath -s "$1")
cd "$(dirname "$sums")/web/live"
sha256sum --quiet -c "$sums"
[ "$(find . ! -type d | LC_ALL=C sort)" = "$(sed 's/^[^ ]*  //' "$sums" | LC_ALL=C sort)" ]
