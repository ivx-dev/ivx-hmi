#!/bin/sh
# Launch the smoke binary offscreen with an empty environment, then check what
# it is: built by GCC 15.3.0 only, loaded by the SDK's loader, and every library
# initialised at run time (Qt plugins included) taken from the SDK, Qt or the
# pinned sysroot, with no Python or PySide anywhere.
#
# The library path is the binary's own RUNPATH (Qt and the sysroot) passed as
# LD_LIBRARY_PATH: RUNPATH applies only to the binary's direct libraries, and
# Qt's libraries carry their own ($ORIGIN), so without it their dependencies
# would fall through to the host's default directories.
set -eu
bin=$1
expected='{"qt":"6.12.0","shown":"native C++ to QML","width":1280,"height":400}'

comments=$(readelf -p .comment "$bin" | grep -o 'GCC: .*' | sort -u)
echo "$comments"
[ "$comments" = "GCC: (GNU) 15.3.0" ] || { echo "foreign compiler" >&2; exit 1; }

interp=$(readelf -l "$bin" | sed -n 's/.*Requesting program interpreter: \(.*\)]/\1/p')
case "$interp" in */sysroots/x86_64-pokysdk-linux/lib/ld-linux-x86-64.so.2) ;; *) echo "host loader $interp" >&2; exit 1 ;; esac
sdk=${interp%/lib/ld-linux-x86-64.so.2}
libs=$(readelf -d "$bin" | sed -n 's/.*Library runpath: \[\(.*\)\]/\1/p')
case "$libs" in */external/+hmi_deps+qt/qt/lib:*/external/+hmi_deps+noble_sysroot/root/usr/lib/x86_64-linux-gnu) ;;
  *) echo "unexpected RUNPATH $libs" >&2; exit 1 ;; esac

debug=$(mktemp)
trap 'rm -f "$debug"' EXIT
out=$(cd "$(dirname "$bin")" && timeout 30 env -i HOME=/nonexistent LC_ALL=C.UTF-8 \
    LD_LIBRARY_PATH="$libs" LD_DEBUG=libs LD_DEBUG_OUTPUT="$debug" \
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "./$(basename "$bin")" 2>/dev/null | tail -1)
echo "$out"
[ "$out" = "$expected" ] || { echo "unexpected output, wanted $expected" >&2; exit 1; }

loaded=$(cat "$debug".* | sed -n 's/.*calling init: //p' | sort -u)
rm -f "$debug".*
echo "$loaded" | sed 's|.*/external/|external/|'
[ "$(echo "$loaded" | grep -c .)" -gt 20 ] || { echo "too few libraries traced" >&2; exit 1; }
if echo "$loaded" | grep -Ei 'libpython|pyside|shiboken'; then echo "Python in the process" >&2; exit 1; fi
echo "$loaded" | while read -r lib; do
  case "$lib" in
    "$sdk"/*|*/external/+hmi_deps+qt/qt/*|*/external/+hmi_deps+noble_sysroot/root/*) ;;
    *) echo "library from outside the pinned inputs: $lib" >&2; exit 1 ;;
  esac
done
