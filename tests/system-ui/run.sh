#!/bin/sh
# Offscreen, empty environment, the binary's own RUNPATH as the library path.
# Fonts come from the pinned sysroot. Screenshots land in the test outputs.
# The persona fixture gets its own launcher with its own pinned library path:
# the System UI hands a component a minimal environment (no LD_LIBRARY_PATH),
# and the binary's RUNPATH does not reach Qt's indirect dependencies (libEGL).
set -eu
runpath() { readelf -d "$1" | sed -n 's/.*Library runpath: \[\(.*\)\]/\1/p'; }
libs=$(runpath "$1")
launcher="$TEST_TMPDIR/ivx-persona-launcher"
printf '#!/bin/sh\nexport LD_LIBRARY_PATH=%s\nexec %s "$@"\n' "'$(runpath "${11}")'" "'$PWD/${11}'" > "$launcher"
chmod +x "$launcher"
fonts=${libs##*:}/../../share/fonts/truetype/dejavu
# Fontconfig reads the host's /etc/fonts unless told otherwise, and there a missing family falls back to whatever the host has:
# the pinned sysroot's rules (hinting and the rest, as on Ubuntu), only the fonts named here, and its cache in the test's folder.
fc="$TEST_TMPDIR/fontconfig"
mkdir -p "$fc"
printf '<fontconfig><include>%s</include><dir>%s</dir><cachedir>%s</cachedir></fontconfig>\n' "${libs##*:}/../../../etc/fonts/conf.d" "$fonts" "$fc/cache" >"$fc/fonts.conf"
exec timeout 60 env -i HOME="$TEST_TMPDIR" XDG_CACHE_HOME="$TEST_TMPDIR" LC_ALL=C.UTF-8 \
    LD_LIBRARY_PATH="$libs" QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
    QT_QPA_FONTDIR="$fonts" FONTCONFIG_FILE="$fc/fonts.conf" TEST_TMPDIR="$TEST_TMPDIR" OUT="${TEST_UNDECLARED_OUTPUTS_DIR:-}" \
    "$1" "$PWD/$2" "$PWD/$3" "$PWD/$4/manifest.json" "$PWD/$5" "$PWD/$6" "$PWD/$7/manifest.json" \
    "$PWD/$8" "$PWD/$9" "$PWD/${10}/manifest.json" "$launcher" "$PWD/${12}" "$PWD/${13}"
