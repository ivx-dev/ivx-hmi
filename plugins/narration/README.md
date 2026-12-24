# What and why: what Nina did, and which of her rules concluded it

The owner: "what I am doing and why: we need this one. It's for debug traceability and accountability."

A list, the newest first. Each line is a step of Nina's own trace: what was asked of which plugin, for whom, how it
ended. A press opens it: the rules that concluded it, each in its own sentence and with its name, and the number of the
row in her log on disk. No model tells any of it, and the card adds nothing: a step without a rule has none in her log.

**Nina serves it** (`served_by: nina` in `plugin.yaml`). The node is in her process, which offers it where this folder is
installed; the plugin has a view and no process, and nothing in `nina/`. Its model is nina-car's
(`core/carcore/port/model/system/nina_narration/package.art`); `plugins/generate plugins/narration` takes it from her main.
While she is away the card says that this may be old, as for any plugin.

| | |
|---|---|
| `apps/NarrationView`, `qml/` | the card |
| `apps/NarrationPlugin` | **for the tests only**: a stand-in for her node, so that CI runs the card without her. No image has it (`SERVED` in `CMakeLists.txt`) |

`//tests/node-plugin:narration_test` is the general check and `narration_own_test` the card's own, both with the stand-in;
`scripts/with-nina narration` has her real node, and `test_air` beside it for something to do.
