# What every plugin of the car has in common

A plugin (IVX-HMI §19.2) is a process of its own with a Theia node, and a view: a library with a second node and
the QML, which IVI Core loads. Theia's scaffold writes both; this is IVX's part of them.

| | For | What |
|---|---|---|
| `Attach` | the process | one for IVI Core, one for Nina: says "I am here", with the name of this start, each time that one appears; tells Nina of every new state |
| `Kept` | the process | what goes on after a crash; and where the folders are that `plugin.yaml` asks for |
| `Settings` | the process | what a person set, kept through a restart and an update |
| `SettingsView.h` | the view's node | the same for a panel: `settings` and `settings_set` |
| `net/Get.h` | the process | what it reads from the internet: a GET, from the hosts it was made with and no others, and an end that waits for nobody. Target `:net`; it alone brings libcurl |
| `//bazel:plugin.bzl` | the build | `NAME.tar`, the folder as it is installed, and `Model`, what the process says of its messages |
| `ViewLink.h` | view and Core | all that crosses between them: states, calls, answers, as Qt's own types |
| `View.h` | the view's node | takes the plugin's events, reads the state on a new connection, makes the person's calls |
| `CarPluginsCard.h` | the view's node | a page that shows and asks for the car's plugins (settings) |
| `lib/`, `proto/` | the build | made by Theia from the models |

The messages (`system.ivx_plugin`), IVI Core's node (`system.ivi_core`) and Nina's (`system.nina_port`) are declared in ivx, in `manifests/*.art` on its
main, and changed there. `plugins/generate` fetches them into `system/`, which Git ignores.

## The rules

- **A start has a name.** Every state carries it with a revision that begins at 1. A higher revision counts; another
  start counts only when its state was read, never from an event, which may be the last word of the one before.
- **Core shows nothing of a start that has not attached.** Until then the view has the last state, and `available` is false.
- **A call has one answer.** The state that it led to is there before it. No answer within 5 s: nobody knows whether
  it was done, and the view says so.
- **Core and Nina know nothing of each other here**, but for one sentence: why she does not take the plugin, which
  `Attach` passes on to IVI Core for the Plugins card. Each has its own `Attach`, on its own thread: one that is away or
  hangs changes nothing for the other, nor for what the plugin does.
  A limit: `PluginAttach.nina` is empty when she takes the plugin and also when she has not answered yet, and Core does
  not wait for her. So the Plugins card says "ready", which is true for a finger, until her refusal comes: 5.0, 5.3 and
  8.1 s in three runs with her process starved (one processor with 12 busy loops, niceness 19); without the niceness she
  answered within her 300 ms. A field `nina_answered` closes it, with the next change of `ivx_plugin.art` that is made
  for another reason, since each changes every plugin's `model`.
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

`plugin.cmake` installs the line for `systemd-tmpfiles` that makes them for the plugin's own user, `ivx-NAME`, as which Theia's
supervisor runs it. In the tests only
these exist, so one that is forgotten fails there and not in the car.

The car's installer makes that user (ivx-docs, IVX-PLT-SUP §5b): no other plugin reads or writes these folders.

A crash of a plugin is nothing that a person should notice, and after the car's start nothing begins by itself:

```cpp
s.kept = std::make_unique<ivx::plugin::Kept>("web-radio");        // in init(), before all else
if (!s.kept->before().empty()) ...                                // take that up again: post it to yourself
s.kept->keep(wanted ? station : "");                              // at each change; false: say so in the log
s.kept->held();                                                   // once it works again
```

It is one text of the plugin's own form. It is gone after an orderly end, and what is taken up again is not written
down until `held()`: if that is what kills the process, the next one begins with nothing.

## Settings

The plugin's process keeps them, in `settings` in its folder `state`; they are typed messages of its model like all
else. The counter shows all of it with one setting. Three places:

1. **The model** has the message `<Node>Settings`: each field is a setting, with its default and limits, and that is
   their only source (`plugins/settings_table.py` says what a field may be; no lists, no secrets).
   `plugins/generate` makes `config/settings.hh` of it. `SettingsGet` and `SettingsSet` are operations like any other.
2. **`plugin.yaml`** has the words, in the order to show them:
   `  - {key: step, label: "Count by", unit: km}`, and with `note: "…"` a sentence under it, at most 160
   characters. The build fails when the keys are not the message's fields.
3. **The process** has a `Settings<...>`, logs what it `said()` at the start, and raises its revision when they
   change, so that every panel reads them again. **The view** hands `isSettings(call)` on to `settings<...>()`.

A value outside its limits changes nothing, and the answer names the key. A stored value that an update made invalid goes
back to its default, alone, and stays in `set_back` until the next set. A file that cannot be read is put aside as
`settings.unreadable`. Without the folder nothing can be set, and the answer is PLUGIN_REFUSED. The installer
removes them with the plugin. A person changes settings, not Nina: `SettingsSet` is not in `nina/tools.yaml`.

Where a person finds them in the System UI is not there yet: it comes with the design of the cards.

## A new plugin

```sh
export THEIA_ROOT=<checkout of Theia at MODULE.bazel's commit>      # its artheia on PATH
plugins/generate plugins/my_radio --id ID                           # ID from ivx's manifests/addresses.yaml
scripts/bazel mod deps --lockfile_mode=update
scripts/bazel test --lockfile_mode=error //tests/node-plugin:my_radio_test
```

That is a whole plugin: a number and a button, tested with all its processes, killed and frozen, with no edit. It comes
from `plugins/template`; `tests/plugins/counter` is the template filled in, and the workflow `Generated files` holds the
two together, so change both. The folder's `README.md` says which files are yours. Then:

1. The model: your state, with `PluginStamp stamp` first, and your operations. `plugins/generate plugins/my_radio`
   after it. An operation that only reads ends in `// reads` (`plugins/operations.py`). Without the mark Nina takes it
   for a deed, which is safe. **The mark on an operation that changes something is the one fault nobody outside your
   process can see**: she would do it unasked. So a plugin's certification looks at this line of the model first; it is
   under the hash that the process says when it attaches.
2. The process: the state broadcast at each change and to who begins to listen. Nothing in a handler waits.
3. The view: how a state becomes a `QVariantMap`, and an operation a call; `qml/` with its expanded view, which decides by
   itself what it shows in the area it has, or `Simple.qml` and `Full.qml`, exchanged by the pane's step (`ivi-core/README.md`), and, for Home, `Card.qml` in `qmldir` and as a `card` in `plugin.yaml`. Only the elements of `ivi-core/catalog` (its README lists
   them); the head, and the panel for your settings, are made by IVI Core.
4. What only your plugin does: `tests/node-plugin/own/my_radio.cpp` (`tests/node-plugin/README.md`).
   One that reads or sets the car runs once against the real Databroker too, with nothing said in the environment: a car named by the
   environment hid that every car was "no car".
5. For Nina: `nina/` as nina-car's `core/carcore/port` describes it, in `plugin_folder` of the `BUILD.bazel`; a second
   `Attach`, for `Peer::Nina`, with `ivx::plugin::Model`, and `changed()` at each change, as the web radio has them;
   `nina = True` in its line in `tests/node-plugin/BUILD.bazel`, and `scripts/with-nina my_radio`. `scripts/nina-check
   my_radio`, in the gate, says in a minute whether she would take it. A plugin that acts, and not only reads, has
   `nina/rules` too; `plugins/build-rules my_radio` makes `nina/rules/build` from it.
   One that only reads says what it is about in a word she has, `about: weather` at the top of `tools.yaml`.
   The first line of `tools.yaml` is `form: 2`: which form of `nina/` it is written in, from the list in 8.11 of the
   specification of her plugins. A Nina that is too old for it says so (from nina-car 728b319 on). Raise it only when
   you use what a later form has: a higher number shuts out every car whose Nina is older.

   | form | what it adds to `tools.yaml` |
   |---|---|
   | 1 | no `form:` line |
   | 2 | `form:`, `about:`, `things:`, `thing:`, `sent.unknown`, `sent.overtaken`; the node's word of its model covers `bounds.options` |
   | 3 | `again:`, on a tool that only reads |
   | 4 | `together:`, several operations as one tool of her voice; `given:`, an argument she is not asked for, on such a tool or on a tool by itself |

   ```yaml
   form: 4
   tools:
     - {name: lamp_on, request: LampOn, reply: LampAnswer, deadline_ms: 1000}      # in a joined tool: no description
     - {name: lamp_off, request: LampOff, reply: LampAnswer, deadline_ms: 1000}
     - name: lamp_auto                                                            # by itself, of the one zone it has
       request: LampAuto
       reply: LampAnswer
       description: "The lamps by themselves, by the daylight."
       given: {zone: cabin}
       deadline_ms: 1000
   together:
     - name: lamp_switch
       description: "Switch the cabin's lamps."
       by: what                                     # the argument that says which
       of: {"on": lamp_on, "off": lamp_off}         # its words, each a tool above
       given: {zone: cabin}
   ```

   Her gate, your rules and your process see the operation, by its own name. Keep by itself what her model does not find
   inside a joined tool, and an argument whose 0 or false asks for something.
   `nina/messages.binpb` and `nina/bounds.options` are made by the build and not committed.
   A deed of hers brings the plugin's page onto the screen by itself (`plugins/screen`). Where that is wrong, or a node of its menu
   fits better, `plugin.yaml` says so at its top; IVI Core does not read it, and a Nina from before lets it be:

   ```yaml
   attention: none                # no deed of it: what it does is heard, or goes on behind the rest
   attention: {boot_open: doors, next: none, seat_warm: {seat: {driver: seats/driver, passenger: seats/passenger}}}
   ```
   **More than one of a thing** (a zone, a lamp): the things are one repeated message
   of the state, with a key (a bounded string or an enum). In `tools.yaml`, at the top,
   `things: {field: zones, key: name, kind: my_zone}`, the kind being a type of your `nina/rules/port.llp`; and
   `thing: zone` on every deed, the field of its request that names one; its `sent` and `say` then speak of that
   thing. Each setting that she can change has an enum of its own beside the value, which your process sets: none, asked,
   confirmed, refused, not_seen, overtaken. It says asked before the call is answered, or she takes the end of an earlier request
   for this one's. A hand that changes the value makes it overtaken. In `sent`, `unknown` has not_seen and none: a process
   that began again knows of no request, and the car may have it all the same; `overtaken` has overtaken, and then she
   says nothing. Both lists on every setting that a hand can change, or two knobs of one zone end her deed two ways.
   `tests/plugins/test_air` is such a plugin, and runs with her in the tests. None that is installed has such a deed yet:
   on the cabin's air there is none before her rules judge whose it is.
6. For an image: `add_subdirectory(plugins/my_radio)` in the top-level `CMakeLists.txt`, at the same time as its package
   in the image's recipe (meta-ivx), which refuses files that no package has.

## A card that Nina serves

Some cards show what Nina herself has: her steps, her timers. Their node is in her process, which offers it where the card is
installed. `served_by: nina` in `plugin.yaml` says so; the plugin is then a view and nothing else (no `system`, `hosts` or
`settings`, no `nina/`), and IVI Core refuses one that asks for more. `plugins/narration` is the first. Its model is Nina's to
change and has its home in ivx, `manifests/nina_NAME.art`: package `nina_NAME` with the nodes `NAMEPlugin` and `NAMEView`, and `plugins/generate` fetches it. For the tests
`apps/NAMEPlugin` is a stand-in for her node: `served = True` in `tests/node-plugin/BUILD.bazel`; with `scripts/with-nina` it
is not started, and `own/NAME_nina.cpp` runs against her own. `SERVED` in its `CMakeLists.txt` keeps the stand-in out of an image.

`served_by: ivi-core` is the third way: a plugin of files for Nina alone, whose node is IVI Core's. There is one, `plugins/screen`.

## Made again

`THEIA_ROOT=<checkout> plugins/generate plugins/NAME`, after a change of a model or of the generator, and as often as one likes: a second run
changes nothing. So a fault in what is made is mended in the generator, and every plugin is made again; never by hand, for the next run
takes that back. The files are committed, and the workflow `Generated files` (`scripts/generated`) makes them again, twice, and compares.

| | |
|---|---|
| made each time | `lib/`, `main/` and `library/` of `apps/*/`; `proto/system/*/*.proto` and `*.options`; `config/`; `.bazelversion`. `lib/` and `proto/` of `plugins/common` and `plugins/screen` |
| written once, then yours, and yours to delete | all else: `impl/`, the model (ivx's, and fetched each time, for a card that Nina serves and for `plugins/profile`), `plugin.yaml`, `qml/`, `web/`, `nina/`, `test/`, `README.md`, `MODULE.bazel` and the `BUILD.bazel` beside them |

The two `BUILD.bazel` of `proto/` are yours too: a package that the model imports anew is written there by hand (`imports`, `deps`).

## One plugin asks another

The model of a port has one home: a package of its own in the repository of the plugin that serves it, with the port's messages and
nothing else. Who asks takes it from there by its build, at a commit it names (`bazel_dep` and `git_override`, as this repository takes
ivx's), and never by a copy. A test of the one who asks starts
the real one who serves. While the package is not there, a test fetches the messages at the other's head and fails on any difference.
The answer may be missing: the plugin that asks says so on its view and stays whole.

## A plugin in the place of one in the image

It keeps the name, the id, the package of messages and the nodes, so that Nina's side is unchanged, and carries the `nina/` folder whole;
her plugin check passes in its own repository. The car's climate is such a plugin: `ivx-plugin-hvac`, of its own repository. What Nina has of
it (its messages and `nina/`) is the public `ivx-dev/ivx-climate`; ivx-hmi's simple climate is removed (26 December 2026).

## What a plugin's package may have

The marketplace gives a plugin's package to every car, so it has files in the plugin's own places alone: its folder, its process, its file of
the supervisor's tree, its `tmpfiles.d`. A unit, a mount, a udev rule, and above all a right to the vehicle (`/etc/ivx/vehicle/*.scope`) are a second
package, `ivx-NAME-system`, that a bundle brings and the marketplace never does. The plugin's package asks for it, so a car without it
refuses the plugin.

## The interface, as one number

What it is, for a plugin in a repository of its own: [`protocol/`](../../protocol/README.md).

`plugins/INTERFACE` is a number of all that crosses between a plugin and the shell when they run: `ViewLink.h`, the messages here, what the
catalog's elements let a view set and call, what a page has as `ivx`. A plugin that is released alone asks for this number and not for the
shell's commit. `scripts/plugin-interface --text` prints what it is made of. A comment or a new look leaves it; when it changes, every plugin has
to be built again, so `//tests/plugin-tool:interface_test` fails until `scripts/plugin-interface --write` says that it is meant.
