#!/bin/sh
# same.sh SUMS CAR.js SettingsWeb.qml: the files under web/live/ beside SUMS are those it names, and no others; and the car shows
# the cards of Live's that Nina Qt shows, but for the one that the owner left out here.
set -eu
listed() { sed -n "s/.*\\b$1\\b[^[]*\(\\[\"[^]]*\\]\).*/\\1/p" "$2" | head -1; }
for list in cards notHere; do
    [ -n "$(listed $list "$2")" ] && [ "$(listed $list "$2")" = "$(listed $list "$3" | sed 's/, "nina-models-card"//')" ] || { echo "$list: $(listed $list "$2") here, $(listed $list "$3") in Nina Qt" >&2; exit 1; }
done
sums=$(realpath -s "$1")
cd "$(dirname "$sums")/web/live"
sha256sum --quiet -c "$sums"
[ "$(find . ! -type d | LC_ALL=C sort)" = "$(sed 's/^[^ ]*  //' "$sums" | LC_ALL=C sort)" ]
