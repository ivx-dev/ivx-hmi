# shellcheck shell=sh
# Sourced by scripts/with-nina, scripts/nina-check and plugins/build-rules: Nina's sources, as her own
# CI has them, in $cache (~/.cache/ivx/nina, or NINA_CACHE); her checkout in $car: nina-car's main, or
# NINA_CAR=<checkout> for another state of it.
cache=${NINA_CACHE:-$HOME/.cache/ivx/nina}
mkdir -p "$cache/bin"
get() {  # REPOSITORY COMMIT-OR-BRANCH
    at=$cache/${1#*/}
    [ -d "$at" ] || git clone -q "https://github.com/$1.git" "$at"
    git -C "$at" remote set-url origin "https://github.com/$1.git"     # one that has moved
    git -C "$at" fetch -q origin "$2"
    git -C "$at" -c advice.detachedHead=false checkout -q FETCH_HEAD
}
car=${NINA_CAR:-}
[ -n "$car" ] || { get ivx-dev/nina-car main; car=$cache/nina-car; }
echo "nina-car $(git -C "$car" rev-parse HEAD), ivx-hmi $(git rev-parse HEAD)"
pin() { sed -n "s/^ *$1: *//p" "$car/.github/workflows/ci.yml"; }
get metis-lang-dev/metis-lang "$(pin PIN_METIS_LANG)"
get ivx-dev/nina-car-personality-plugin "$(pin PIN_CAR_PERSONALITY)"
get nina-ai-dev/nina-narratives "$(pin PIN_NARRATIVES)"  # the rules have links into it
personality=$cache/nina-car-personality-plugin

folder() { if [ -n "${outside:-}" ]; then echo "$outside"; else for d in "plugins/$1" "tests/plugins/$1"; do [ ! -d "$d" ] || echo "$d"; done; fi; }  # PACKAGE: where its sources are
programs() { programs_as "" "$cache/bin/" "$@"; }  # her programs of these names, into $cache/bin
programs_as() {  # TAG FOLDER PROGRAM...: built with this tag as well
    tags=grpc${1:+,$1} into=$2
    shift 2
    runtime=$cache/metis-lang/runtime
    cmake -S "$runtime" -B "$runtime/build" >/dev/null
    cmake --build "$runtime/build" -j4 >/dev/null
    (
        export GOWORK=off GOFLAGS=-p=4 CGO_CFLAGS="-I$runtime/c" CGO_LDFLAGS="-L$runtime/build -Wl,-rpath,$runtime/build"
        cd "$car/core"
        for program; do go build -tags "$tags" -o "$into" "./cmd/$program"; done
    )
}
unpack() {  # PACKAGE FOLDER: the plugin as it is installed, built, in FOLDER; from its own repository if $outside names one
    tar=$(echo "$1" | tr _ -).tar
    if [ -n "${outside:-}" ]; then
        (cd "$outside" && scripts/bazel build --lockfile_mode=error "//:$tar")
        tar -C "$2" -xf "$outside/$(cd "$outside" && scripts/bazel cquery --lockfile_mode=error --output=files "//:$tar" 2>/dev/null)"
    else
        scripts/bazel build --lockfile_mode=error "@$1//:$tar"
        tar -C "$2" -xf "$(scripts/bazel cquery --lockfile_mode=error --output=files "@$1//:$tar" 2>/dev/null)"
    fi
}
prefix() {  # PACKAGE: how its tools and verbs begin, from ivx's ledger
    curl -sSf --retry 3 --max-time 30 https://raw.githubusercontent.com/ivx-dev/ivx/main/manifests/addresses.yaml |
        sed -n "s/^ *- {id: .* name: $(echo "$1" | tr _ -), prefix: \([a-z0-9]*\),.*/\1/p" | grep . ||
        { echo "$1 has no prefix in ivx's manifests/addresses.yaml" >&2; return 1; }
}
readable() {  # PACKAGE FOLDER: would she take it, as when it attaches
    begins=$(prefix "$1") || return 1
    "$cache/bin/nina-plugin-check" -prefix "$begins" -car "$personality" "$2/$(echo "$1" | tr _ -)"
}
