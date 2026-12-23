# What every plugin of the car has in common

A plugin (IVX-HMI §19.2) is a process of its own with a Theia node, and a view: a library with a second node and
the QML, which IVI Core loads. Theia's scaffold writes both; this is IVX's part of them.

| | For | What |
|---|---|---|
| `Attach` | the process | one for IVI Core, one for Nina: says "I am here", with the name of this start, each time that one appears; tells Nina of every new state |
| `Kept` | the process | what goes on after a crash; and where the folders are that `plugin.yaml` asks for |
| `//bazel:plugin.bzl` | the build | `NAME.tar`, the folder as it is installed, and `Model`, what the process says of its messages |
| `ViewLink.h` | view and Core | all that crosses between them: states, calls, answers, as Qt's own types |
| `View.h` | the view's node | takes the plugin's events, reads the state on a new connection, makes the person's calls |
| `lib/`, `proto/` | the build | made by Theia from the models |

The messages (`system.ivx_plugin`), IVI Core's node (`system.ivi_core`) and Nina's (`system.nina_port`) are declared in ivx, in `manifests/*.art` on its
main, and changed there. `plugins/generate` fetches them into `system/`, which Git ignores.

## The rules

- **A start has a name.** Every state carries it with a revision that begins at 1. A higher revision counts; another
  start counts only when its state was read, never from an event, which may be the last word of the one before.
- **Core shows nothing of a start that has not attached.** Until then the view has the last state, and `available` is false.
- **A call has one answer.** The state that it led to is there before it. No answer within 5 s: nobody knows whether
  it was done, and the view says so.
- **Core and Nina know nothing of each other here.** Each has its own `Attach`, on its own thread: one that is away or
  hangs changes nothing for the other, nor for what the plugin does.
- **Nina is told that the state changed, not what it is.** She asks. Only the newest revision is told when several come at once.
- **Nothing of the library stays with Core after an unload.** So no `QStringLiteral` in what is handed over.

## Folders, and going on after a crash

The process has no root rights and can write nowhere, but where its `plugin.yaml` asks:

```yaml
system:
  folders: [run, state]
```

| | | |
|---|---|---|
| `run` | `/run/ivx-plugins/NAME` | empty after the car's start |
| `state` | `/var/lib/ivx-plugin-state/NAME` | stays over restarts and updates; goes with the plugin when it is removed |

`plugin.cmake` installs the line for `systemd-tmpfiles` that makes them for the supervisor's user. In the tests only
these exist, so one that is forgotten fails there and not in the car.

All plugins run as one user today. So this guards against mistakes and not against a bad plugin, which could write into
another's folder: nothing secret goes there until each plugin has a user of its own.

A crash of a plugin is nothing that a person should notice, and after the car's start nothing begins by itself:

```cpp
s.kept = std::make_unique<ivx::plugin::Kept>("web-radio");        // in init(), before all else
if (!s.kept->before().empty()) ...                                // take that up again: post it to yourself
s.kept->keep(wanted ? station : "");                              // at each change; false: say so in the log
s.kept->held();                                                   // once it works again
```

It is one text of the plugin's own form. It is gone after an orderly end, and what is taken up again is not written
down until `held()`: if that is what kills the process, the next one begins with nothing.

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
5. For Nina: `nina/` as nina-car's `core/carcore/port` describes it, `plugin_folder` in the plugin's `BUILD.bazel`,
   `client nina requires PluginCore` in the model, and a second `Attach` with `ivx::plugin::Model`, as the web radio has it.
   `nina/messages.binpb` and `nina/bounds.options` are made by the build and not committed.
6. The module in this repository's `MODULE.bazel` and `.bazelignore`.
7. Its line in `tests/node-plugin/BUILD.bazel`: `node_plugin("NAME", "Node")`. That is the general check of all its
   processes, killed and frozen; `nina = True` and `scripts/with-nina NAME` are the same with the real Nina.
8. For an image: a `CMakeLists.txt` with `ivx_plugin(...)` (`plugins/plugin.cmake`, as `plugins/web_radio`), and its
   folder in the top-level `CMakeLists.txt`.

After a change of a model: `THEIA_ROOT=<checkout> plugins/generate plugins/NAME`. The files it makes are committed;
the workflow `Generated files` makes them again and compares.
