#!/bin/sh
# fuzz.cpp under clang's libFuzzer with ASan and UBSan, with the bounds of the
# old ivx-experience stress job. OUTSIDE the pinned toolchain (GCC 15.3 has no
# sanitizer runtimes): it uses the host's clang, is not part of scripts/ci host,
# and runs nightly and on changes under experience/attention/ (.github/workflows/fuzz.yml).
#
#   experience/attention/fuzz-sanitizers.sh [clang++]
set -eu
cxx=${1:-clang++}
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"$cxx" --version | head -1
"$cxx" -std=c++17 -g -O1 -Wall -Wextra -Werror \
    -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
    fuzz.cpp policy.cpp -o "$out/policy_fuzz"
"$out/policy_fuzz" -runs=10000 -max_len=400 -seed=42 -artifact_prefix="$out/"
