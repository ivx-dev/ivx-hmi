#!/bin/sh
# Build aud-graph-check and aud-access-check with a target's Yocto SDK, from a clean ivx-hmi commit,
# with a sha256 file and the build facts. The SDK says which machine it is for:
#   x86_64 (the emulator image)      <artifacts>/ivx-hmi/<commit>/
#   aarch64 (raspberrypi4, bench)    <artifacts>/ivx-hmi/<commit>/aarch64/
# The emulator system tests (s-223d3b6a) take the binary from there.
#
#   audio/build-graph-check.sh <sdk-dir> <artifacts-dir>
set -eu
[ $# -eq 2 ] || { echo "usage: $0 <sdk-dir> <artifacts-dir>" >&2; exit 2; }
sdk=$(cd "$1" && pwd)
cd "$(dirname "$0")/.."
if [ -n "$(git status --porcelain --untracked-files=no -- audio)" ]; then
    echo "audio/ has uncommitted changes: the binary must name its commit" >&2
    exit 1
fi
commit=$(git rev-parse HEAD)
setup=$(ls "$sdk"/environment-setup-* | head -1)
# The SDK's setup script needs a clean environment and a POSIX shell.
arch=$(env -i HOME="$HOME" PATH=/usr/bin:/bin sh -c '. "$1" >/dev/null && printf %s "$OECORE_TARGET_ARCH"' sh "$setup")
case "$arch" in
    x86_64) out="$2/ivx-hmi/$commit" elf="X86-64" ;;
    aarch64) out="$2/ivx-hmi/$commit/aarch64" elf="AArch64" ;;
    *) echo "$setup is for '$arch': neither x86_64 nor aarch64" >&2; exit 1 ;;
esac
mkdir -p "$out"
env -i HOME="$HOME" PATH=/usr/bin:/bin sh -c '
    . "$1" && cd audio &&
    $CXX -std=c++17 -O2 -Wall -Werror Policy.cpp PipeWire.cpp graph_check.cpp \
        $(pkg-config --cflags --libs libpipewire-0.3) -lm -o "$2/aud-graph-check" &&
    $CXX -std=c++17 -O2 -Wall -Werror access_check.cpp \
        $(pkg-config --cflags --libs libpipewire-0.3) -o "$2/aud-access-check" &&
    $READELF -h "$2/aud-graph-check" | grep -q "Machine:.*$5" &&
    { echo "commit $3"; echo "machine $OECORE_TARGET_ARCH"; echo "sdk $(cat "$4"/version-* | tr "\n" " ")";
      echo "cxx $($CXX --version | head -1)";
      echo "libpipewire $(pkg-config --modversion libpipewire-0.3)"; } > "$2/BUILDINFO"
' sh "$setup" "$(cd "$out" && pwd)" "$commit" "$sdk" "$elf"
(cd "$out" && sha256sum aud-graph-check > aud-graph-check.sha256 && sha256sum aud-access-check > aud-access-check.sha256 && cat aud-graph-check.sha256 BUILDINFO)
