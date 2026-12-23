#!/bin/bash
# Builds the spike into an empty folder:
#   P=<folder> THEIA=<theia bfa3cb40> ARTHEIA=<artheia 58d4583> WAMR=<wasm-micro-runtime 2.4.6> MODEL=<the plugin
#   model's folder, from s-9cfbb379: assemble.py and system/> IVX=<ivx> QT=<a Qt 6.12 for this machine>
#   CMAKE=<cmake 3.25 or later> BAZEL=<bazel 9.1.0> prepare.sh
# Every compiler runs under a bound on its memory.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
bound() { systemd-run --user --scope -q -p MemoryMax=12G -p MemorySwapMax=0 nice "$@"; }
mkdir -p "$P"/{shims,runs,model/system/ivx/{layer,plugins},gen,nanopb,ws/host}
P=$(cd "$P" && pwd)

# the model: the radio, its view and a stand-in of the audio service, as one package
cp "$MODEL/assemble.py" "$P/model/"
cp -r "$MODEL"/system/ivx/{plugin,audio} "$P/model/system/ivx/"
cp -r "$MODEL/system/ivx/plugins/radio" "$P/model/system/ivx/plugins/"
cp "$here/model/component.art" "$P/model/system/ivx/layer/"
rsync -a --exclude apps --exclude '*.py' --exclude '*.sh' --exclude README.md "$IVX/sitl/remote/" "$P/ws/"
mkdir -p "$P/ws/manifest"
rsync -a "$IVX/sitl/remote/manifest/" "$P/ws/manifest/"
for d in manifest system proto/system; do mv "$P/ws/$d/ivxapi" "$P/ws/$d/ivxlayer"; done
grep -rl ivxapi "$P/ws" | xargs sed -i 's/ivxapi/ivxlayer/g'
sed "s#@THEIA_ROOT@#$THEIA#" "$P/ws/MODULE.bazel.in" > "$P/ws/MODULE.bazel"
printf 'THEIA_ROOT=%s\nname=ivxlayer\n' "$THEIA" > "$P/ws/.theia"
sed -i "s/children=\['console', 'tuner'\]/children=['ivx_audiod', 'web_radio', 'system_ui']/" "$P/ws/manifest/ivxlayer/executor.py"
python3 -I "$P/model/assemble.py" "$P/model" "$P/ws/system/ivxlayer"

# the tools, on a PATH of their own
venv=$(cd "$IVX" && IVX_WORKSPACE="$P/work" scripts/remote-env)
printf '#!/bin/sh\nexec "%s/bin/python" -m artheia.cli "$@"\n' "$venv" > "$P/shims/artheia"
printf '#!/bin/sh\nexec "%s" --nohome_rc --output_user_root="%s/bazel" "$@"\n' "$BAZEL" "$P" > "$P/shims/bazel"
printf '#!/bin/sh\nexec "%s/bin/python" "%s/tools/tdb/tdb.py" "$@"\n' "$venv" "$THEIA" > "$P/shims/tdb"
printf '#!/bin/sh\nexit 1\n' > "$P/shims/sudo"
chmod +x "$P"/shims/*
cat > "$P/env.sh" <<ENV
export P=$P THEIA_ROOT=$THEIA PYTHONPATH=$ARTHEIA THEIA_WORKSPACE=$P/ws THEIA_INVOCATION_CWD=$P/ws PYTHONDONTWRITEBYTECODE=1
export PATH=$P/shims:$venv/bin:$THEIA:/usr/bin:/bin:/usr/sbin:/sbin
unset LD_LIBRARY_PATH
ENV
. "$P/env.sh"

# the module host
bound cmake -S "$here/host" -B "$P/host" -DWAMR="$WAMR" > "$P/host.log" 2>&1
bound make -j6 -C "$P/host" >> "$P/host.log" 2>&1

# the nodes: each composition is a process; of the System UI's only the library slice is used
cd "$P/ws"
artheia gen-fc system/ivxlayer/component.art --out apps --proto-out proto > "$P/gen-fc.log"
artheia gen-manifest system/ivxlayer/component.art manifest/ivxlayer/manifest.py > "$P/gen-manifest.log"
cp "$here"/node/RadioPlugin_* "$here"/node/{trace,typed}.h "$here"/host/{module,json}.h apps/RadioHost/impl/
cp "$here"/node/AudioServiceExample_handlers.cc "$here"/node/trace.h apps/AudioStandIn/impl/
cp "$here"/view/RadioView_state.hh apps/SystemUi/impl/
install -m 0644 "$P"/host/lib*.a host/
cat > host/BUILD.bazel <<'BUILD'
load("@rules_cc//cc:defs.bzl", "cc_import")
package(default_visibility = ["//visibility:public"])
cc_import(name = "vmlib", static_library = "libvmlib.a")
cc_import(name = "module_host", static_library = "libmodule-host.a", deps = [":vmlib"])
BUILD
sed -i 's/"RadioPlugin_state.hh",/"RadioPlugin_state.hh", "module.h", "json.h", "trace.h", "typed.h",/; s/includes = \[".."\]/includes = ["..", "."]/; s#"//apps/RadioHost/lib:ivxlayer_lib",#"//apps/RadioHost/lib:ivxlayer_lib", "//host:module_host",#' apps/RadioHost/impl/BUILD.bazel
sed -i 's/"AudioServiceExample_state.hh",/"AudioServiceExample_state.hh", "trace.h",/; s/includes = \[".."\]/includes = ["..", "."]/' apps/AudioStandIn/impl/BUILD.bazel
theia manifest ivxlayer > "$P/manifest.log" 2>&1
bound theia install ivxlayer > "$P/install.log" 2>&1
bound bazel build --jobs=6 @pero_theia//services/log/main:log > "$P/log.log" 2>&1

# the Qt program, with the same messages
cp "$(dirname "$(find "$P/bazel" -name pb_decode.c | head -1)")"/pb*.[ch] "$P/nanopb/"
mkdir -p "$P/gen/system/ivxlayer"
(cd proto/system/ivxlayer && nanopb_generator -q -I . -D "$P/gen/system/ivxlayer" ivxlayer.proto)
(cd "$THEIA/platform/runtime/proto" && nanopb_generator -q -I . -D "$P/gen" platform_runtime/runtime.proto)
bound "$CMAKE" -S "$here/view" -B "$P/view" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT" -DWS="$P/ws" \
  -DTHEIA="$THEIA" -DNANOPB="$P/nanopb" -DGEN="$P/gen" > "$P/view.log" 2>&1
bound make -j6 -C "$P/view" >> "$P/view.log" 2>&1
bazel shutdown
echo "built in $P"
