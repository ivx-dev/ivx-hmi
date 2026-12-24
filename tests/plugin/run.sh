#!/bin/sh
# run.sh BINARY [FILE...]: offscreen, empty environment, the binary's own RUNPATH.
# Unix socket paths are short, so the sockets get a directory of their own.
# One clock, UTC: the pinned C library does not find the host's zone and the web engine does, so between the host's
# midnight and UTC's a page and its test had two dates.
# Chromium's sandbox needs a user namespace, which a test machine may not allow; the product has it.
set -eu
libs=$(readelf -d "$1" | sed -n 's/.*Library runpath: \[\(.*\)\]/\1/p')
# PipeWire's modules from the same pinned packages as its library, never the host's,
# and a runtime directory with no daemon in it.
pw=$(echo "$libs" | tr ':' '\n' | grep pipewire || true)
run=$(mktemp -d /tmp/ivx-plugin.XXXXXX)
trap 'chmod -R u+w "$run"; rm -r "$run"' EXIT
binary=$PWD/$1
# Qt's web engine starts a program of its own, built for the host's loader; these libraries need the binary's.
loader=$(readelf -l "$1" | sed -n 's/.*program interpreter: \(.*\)\]/\1/p')
engine=$(echo "$libs" | tr ':' '\n' | grep '/qt/lib$' | head -n 1)/../libexec/QtWebEngineProcess
printf '#!/bin/sh\nexec "%s" "%s" "$@"\n' "$loader" "$engine" >"$run/web-process"
chmod +x "$run/web-process"
shift
for file; do
    shift
    case $file in /*) ;; *) file=$PWD/$file ;; esac
    set -- "$@" "$file"
done
timeout "${DRIVE_SECONDS:-270}" env -i TZ=UTC HOME="$TEST_TMPDIR" XDG_CACHE_HOME="$TEST_TMPDIR" LC_ALL=C.UTF-8 LD_LIBRARY_PATH="${LIBS_BESIDE:+$LIBS_BESIDE:}$libs" \
    QTWEBENGINE_DISABLE_SANDBOX=1 QTWEBENGINEPROCESS_PATH="$run/web-process" QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_QPA_FONTDIR="${libs##*:}/../../share/fonts/truetype/dejavu" \
    PIPEWIRE_MODULE_DIR="$pw/pipewire-0.3" SPA_PLUGIN_DIR="$pw/spa-0.2" \
    PIPEWIRE_CONFIG_DIR="$pw/../../share/pipewire" PIPEWIRE_RUNTIME_DIR="$run" \
    TEST_TMPDIR="$TEST_TMPDIR" RUN="$run" DRIVE="${DRIVE:-}" JUDGE="${JUDGE:-}" OUT="${TEST_UNDECLARED_OUTPUTS_DIR:-}" \
    ${IVX_PAGES_ADDRESS:+"IVX_PAGES_ADDRESS=$IVX_PAGES_ADDRESS"} ${PROXY:+"PROXY=$PROXY"} ${SECONDS_OF_FILM:+"SECONDS_OF_FILM=$SECONDS_OF_FILM"} ${ALSA_CONFIG_PATH:+"ALSA_CONFIG_PATH=$ALSA_CONFIG_PATH"} ${ALSA_PLUGIN_DIR:+"ALSA_PLUGIN_DIR=$ALSA_PLUGIN_DIR"} "$binary" "$@"
