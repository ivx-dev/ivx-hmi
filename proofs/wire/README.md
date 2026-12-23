# The web radio as a node: what is left of the spike

Step 1 of the work package `ivx-wire-proof` (IVX-HMI §19.2) showed typed messages between a plugin's node and a node inside
the System UI. The plugin's node ran a WebAssembly module there. The owner decided on 23 December 2026 that a car plugin's
lower part is an ordinary C++ node, so the interpreter, the node around it and the scripts that built and ran the whole
are gone; commit `64c1066` is the last that has them.

Kept to be read, until Theia's plugin scaffold replaces it. Nothing builds it as it stands.

| folder | what it is |
|---|---|
| `view/` | a Qt program with a generated library node and a QML binding: how a node starts inside Qt's process, how what it hears reaches Qt's thread |
| `node/` | a stand-in for the audio service which grants everything, and the trace both sides write |
| `model/` | the composition: three processes |

The radio itself is `plugins/web-radio/radio`.
