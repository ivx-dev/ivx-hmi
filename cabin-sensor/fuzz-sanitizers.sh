#!/bin/sh
# fuzz.cpp under clang's libFuzzer with ASan and UBSan, then fuzz_main.cpp's 300000 inputs and the other tests under ASan and
# UBSan. OUTSIDE the pinned toolchain (its GCC has no sanitizer runtimes), with the host's clang, as
# experience/attention/fuzz-sanitizers.sh; not part of scripts/ci host.
#
#   cabin-sensor/fuzz-sanitizers.sh [clang++ [RUNS]]
set -eu
cxx=${1:-clang++}
runs=${2:-300000}
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"$cxx" --version | head -1
build() {
    san=$1; shift
    "$cxx" -std=c++17 -g -O1 -Wall -Wextra -Werror -fsanitize="$san" -fno-sanitize-recover=all -fno-omit-frame-pointer "$@"
}
parts="Frame.cpp Radar.cpp People.cpp Settings.cpp"
# shellcheck disable=SC2086
{
    build fuzzer,address,undefined fuzz.cpp $parts -o "$out/fuzz"
    build address,undefined fuzz.cpp fuzz_main.cpp $parts -o "$out/fuzz_main"
    build address,undefined frame_test.cpp $parts -o "$out/frame_test"
    build address,undefined radar_test.cpp $parts -o "$out/radar_test"
}
# clang 14's ASan crashes at random before main where the kernel randomises addresses widely.
run() { if setarch -R true 2>/dev/null; then setarch -R "$@"; else "$@"; fi; }
run "$out/frame_test"
run "$out/radar_test" config/places.conf
run "$out/fuzz_main"
run "$out/fuzz" -runs="$runs" -max_len=2000 -seed=42 -artifact_prefix="$out/" > "$out/log" 2>&1 || { tail -40 "$out/log"; exit 1; }
tail -3 "$out/log"
