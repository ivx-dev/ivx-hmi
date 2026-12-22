#!/bin/sh
# Runs AUD's PipeWire backend test against a private daemon from the pinned
# noble packages: run-pipewire.sh <test binary> <pipewire ROOT> <sysroot ROOT> <config>
set -eu
bin=$1
pw=$(cut -d' ' -f2 "$2")
sys=$(cut -d' ' -f2 "$3")
conf=$(pwd)/$4
# A socket path must fit in 108 bytes: the sandbox's TEST_TMPDIR does not.
run=$(mktemp -d /tmp/ivx-aud-pw.XXXXXX)
trap 'rm -rf "$run"' EXIT
lib=$pw/usr/lib/x86_64-linux-gnu
export PIPEWIRE_RUNTIME_DIR=$run PIPEWIRE_REMOTE=pipewire-0
export PIPEWIRE_MODULE_DIR=$lib/pipewire-0.3 SPA_PLUGIN_DIR=$lib/spa-0.2 PIPEWIRE_CONFIG_DIR=$pw/usr/share/pipewire
export PIPEWIRE_DEBUG=${PIPEWIRE_DEBUG:-1}
export PW_BIN=$pw/usr/bin/pipewire PW_LIBS=$lib:$sys/usr/lib/x86_64-linux-gnu PW_CONF=$conf
LD_LIBRARY_PATH=$PW_LIBS "$bin"
