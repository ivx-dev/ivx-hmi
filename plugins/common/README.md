# What every plugin of the car has in common

A plugin (IVX-HMI §19.2) is a process of its own with a Theia node, and a view: a library with a second node and
the QML, which IVI Core loads. Theia's scaffold writes both; this is IVX's part of them.

| | For | What |
|---|---|---|
| `Attach` | the process | says to IVI Core "I am here", with the name of this start, each time Core appears |
| `ViewLink.h` | view and Core | all that crosses between them: states, calls, answers, as Qt's own types |
| `View.h` | the view's node | takes the plugin's events, reads the state on a new connection, makes the person's calls |
| `lib/`, `proto/` | the build | made by Theia from the models |

The messages (`system.ivx_plugin`) and IVI Core's node (`system.ivi_core`) are declared in ivx, in `manifests/*.art` on its
main, and changed there. `plugins/generate` fetches them into `system/`, which Git ignores.

## The rules

- **A start has a name.** Every state carries it with a revision that begins at 1. A higher revision counts; another
  start counts only when its state was read, never from an event, which may be the last word of the one before.
- **Core shows nothing of a start that has not attached.** Until then the view has the last state, and `available` is false.
- **A call has one answer.** The state that it led to is there before it. No answer within 5 s: nobody knows whether
  it was done, and the view says so.
- **Nothing of the library stays with Core after an unload.** So no `QStringLiteral` in what is handed over.

## A new plugin

```sh
mkdir plugins/NAME && cd plugins/NAME
theia init --kind plugin --name NAME --id ID --node-type 0xd0495301 --view-type 0xd0495302 --shared <ivx>/manifests/ivx_plugin.art
```

ID is from ivx's `manifests/addresses.yaml`. Then, as `tests/plugins/counter`, the smallest example, has it:

1. The model: `system.ivi_core` imported, `client core requires PluginCore`, `PluginStamp stamp` first in the state.
2. The process: `Attach` in `init()`, the state broadcast at each change and to who begins to listen.
3. The view: `loaded()`, `init()`, `info()`, `event()` handed to `ivx::View<Plugin>`; `Plugin` says how a state
   becomes a `QVariantMap` and how an operation becomes a call.
4. `qml/` with `Panel.qml`, `Card.qml` and `qmldir`; `plugin.yaml` with the id and no `module` (`ivi-core/README.md`).
5. The module in this repository's `MODULE.bazel` and `.bazelignore`.

After a change of a model: `THEIA_ROOT=<checkout> plugins/generate plugins/NAME`. The files it makes are committed;
the workflow `Generated files` makes them again and compares.
