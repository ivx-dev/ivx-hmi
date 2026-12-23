# counter

A plugin of the car, id 65001 (IVX-HMI §19.2). Made by `plugins/generate` from `plugins/template`: a number, and a
button that adds to it, until something of its own is in their place.

| Written by hand | What |
|---|---|
| `system/counter/package.art` | the model: its state, its operations, its two nodes |
| `apps/CounterPlugin/impl/` | the process: it alone decides, and tells every change |
| `apps/CounterView/impl/` | how a state becomes what the QML reads, and a press becomes a call |
| `qml/` | what the person sees |
| `plugin.yaml` | what IVI Core and the image must know of it (`ivi-core/README.md`) |

The rest is generated: after a change of the model, `plugins/generate` again. What all plugins share, and what comes
next (Nina, the image), is in `plugins/common/README.md`.

```sh
scripts/bazel test --lockfile_mode=error //tests/node-plugin:counter_test    # with all its processes, killed and frozen
```
