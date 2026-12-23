# The web radio as a node: the spike

Step 1 of the work package `ivx-wire-proof` (IVX-HMI §19.2). A plugin's lower part is a C++ Artheia node which runs the
plugin's shipped WebAssembly module; the System UI holds a generated node of its own and talks to it with typed messages.
Not a product: nothing here is built by Bazel, by CI or into an image. Host evidence only.

| folder | what it is |
|---|---|
| `host/` | the module host: the shipped module in WAMR's interpreter, on a thread of its own, with the contract's functions, sockets and limits; and a driver with which another program can use it |
| `moduletest/` | a stand-in for nina-live's `wasmplug`, so that the radio's own Go tests run against this host without a change |
| `node/` | the handlers of the radio's node, and a stand-in for the audio service which grants everything |
| `view/` | a Qt program with the generated library node and a QML binding |
| `model/` | the composition: three processes. The messages and nodes are the plugin model's, not kept here |
| `run/` | `prepare.sh` builds all of it into an empty folder; `start.sh` runs `steps.sh` under Theia's supervisor; `hostile.py` gives the host modules that misbehave (hand-made, in the script); `trace-steps.sh` shows the calls in `tdb` |

    P=<folder> THEIA=... ARTHEIA=... WAMR=... MODEL=... IVX=... QT=... CMAKE=... BAZEL=... run/prepare.sh
    . <folder>/env.sh
    MODULE=<nina-radio.wasm> run/start.sh NAME                       # evidence in <folder>/runs/NAME
    python3 run/hostile.py $P/host/module-driver
    LOG=<theia's log service> INSTANCES=0 THEIA_TRACE=1 MODULE=... unshare -Urn run/start.sh NAME trace-steps.sh

It needs a machine with TIPC. The trace runs in a network namespace of its own because nodes send it to one fixed address.
