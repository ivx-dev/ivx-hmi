#!/bin/sh
# Build aud-graph-check for the emulator image with its Yocto SDK, from a clean
# ivx-hmi commit, into <artifacts>/ivx-hmi/<commit>/ with a sha256 file and the
# build facts. The emulator system tests (s-223d3b6a) take the binary from there.
#
#   audio/build-graph-check.sh <sdk-dir> <artifacts-dir>
#   e.g. audio/build-graph-check.sh /bigdata/work/ivx-emu/sdk /bigdata/work/ivx-emu/artifacts
set -eu
[ $# -eq 2 ] || { echo "usage: $0 <sdk-dir> <artifacts-dir>" >&2; exit 2; }
sdk=$(cd "$1" && pwd)
cd "$(dirname "$0")/.."
if [ -n "$(git status --porcelain --untracked-files=no -- audio)" ]; then
    echo "audio/ has uncommitted changes: the binary must name its commit" >&2
    exit 1
fi
commit=$(git rev-parse HEAD)
out="$2/ivx-hmi/$commit"
mkdir -p "$out"
setup=$(ls "$sdk"/environment-setup-* | head -1)
# The SDK's setup script needs a clean environment and a POSIX shell.
env -i HOME="$HOME" PATH=/usr/bin:/bin sh -c '
    . "$1" && cd audio &&
    $CXX -std=c++17 -O2 -Wall -Werror Policy.cpp PipeWire.cpp graph_check.cpp \
        $(pkg-config --cflags --libs libpipewire-0.3) -lm -o "$2/aud-graph-check" &&
    { echo "commit $3"; echo "sdk $(cat "$4"/version-* | tr "\n" " ")";
      echo "cxx $($CXX --version | head -1)";
      echo "libpipewire $(pkg-config --modversion libpipewire-0.3)"; } > "$2/BUILDINFO"
' sh "$setup" "$(cd "$out" && pwd)" "$commit" "$sdk"
(cd "$out" && sha256sum aud-graph-check > aud-graph-check.sha256 && cat aud-graph-check.sha256 BUILDINFO)
