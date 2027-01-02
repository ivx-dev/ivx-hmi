# IVI Core

One registry, two kinds of entry. A fixture feature (`features/radio`) is a
generated package whose backend is Core's child process. A plugin has a
`plugin.yaml`, and a plugin with a view is a node (IVX-HMI §19.2): its process is the
supervisor's, and Core never starts or stops it. The old form, a module served by a
plugin host on a socket, is gone (26 December 2026): Core refuses a `plugin.yaml` with
`module`.

| File | What |
|---|---|
| `Yaml` | one YAML document as JSON, strictly |
| `Plugin` | `plugin.yaml`, the platform's table, and whether this device can run a plugin |
| `PluginNodes`, `node/` | Core's own Theia node, and the view nodes that it loads; `node/` alone knows Theia |
| `NodeModel` | what the QML of a node's view gets as `model` |
| `Registry` | discovery, states, generations, the view's library and its items |

## A plugin that is a node

```yaml
name: web-radio
id: 1                           # from ivx manifests/addresses.yaml: the instance of its nodes
targets: [ivx]
needs: [ivx-view/2, audio-focus/1]
view: {...}                     # as below, without `ui`: its operations are typed messages
system: {...}                   # as below
```

`preinstalled: true` (absent: false): the first bundle has it. `removable: false` (absent: true): a person can update it and not
remove it; only with `preinstalled: true`. The shell knows no plugin by its name.

A person can switch a plugin off without removing it (Settings, Plugins: `plugin_switch` {name, on}, which is `CarPluginLive`
with `switch_on` or `switch_off`). It then has no view, tile or menu, its process does not run, and its state in `CarPlugins`
is `off`. The names are in `/var/lib/ivx/switched-off` (`--off FILE`), one a line, which ivx-bundle alone writes; Core reads it
with the plugins. A file that is not there or cannot be read, and the name of a plugin with `removable: false`, switch nothing off.

An `id`. Its process is the supervisor's child; its view is a library with a node
(`plugins/common/README.md`), which Core loads when the plugin is first shown, and unloads. Such a plugin
comes with the image: nothing installs one. Core refuses a library that was built for another plugin, Qt, Theia
runtime or interface, before any of its code runs, and an id that another plugin has.

Core serves `0xd0495302`, instance 0, where the plugins attach; without TIPC, or beside another Core, it says so
and goes on without them. It has one heartbeat, its own. A view node has no handler limit: it may wait for its
plugin, and Core's window does not wait for it. The program that hosts such views must link `node/` whole and
export it (`-rdynamic`), as `system-ui/CMakeLists.txt` does.

## Every field

[`protocol/plugin.schema.json`](../protocol/plugin.schema.json) is the same in full, for a plugin's own repository and its editor;
`//tests/protocol:schema_test` holds it to the reader here. What crosses between a plugin and the car: [`protocol/`](../protocol/README.md).

```
/usr/share/ivx/plugins/tuner/plugin.yaml
/usr/share/ivx/plugins/tuner/view/x86_64/0.1.0/libtuner-view.so     (or aarch64; then its version): its view node
/etc/ivx/services.d/mpd.yaml                                  the platform's
```

```yaml
name: tuner                     # the directory's name
id: 30                          # of its node; a plugin with a view has one
version: 0.1.0                  # and a version: three numbers, for YAML reads 0.10 as a number, which is no version
targets: [ivx]                  # without ivx: skipped
needs: [ivx-view/2]
view:
  title: Radio                  # in the launcher and on the card, at most 12 characters
  library: libtuner-view.so
  qml: Tuner.View            # the module in the library's resources
  icon: radio
  order: 40                     # default 100
  launcher: true                # default; needs a full presentation. false: no button in the top bar; its card on Home, Nina, or its
                                # settings lead to its page, and one with neither menu_of nor configure says in the settings how it is (below)
  restart: true                 # only with a library beside its view that is linked never to be unloaded (a type of Qt's, threads): another
                                # version of it comes with a new start of the System UI, not in place. plugins/plugin.cmake refuses one that does not say it
  menu:                         # its menu, a tree (ivx-docs IVX-HMI-VIEW §3): the root is the plugin; a node a button in its launcher's ellipse
    card: false                 # the root has no page of its own (default true): a press opens its first node with one
    items:                      # in their order, to three levels below the root, at most 8 under one node, ids unique in the tree
      - {id: seats, name: Seats, icon: seats, items: [{id: driver, name: Driver}]}   # its page hears the path as ivx.view or model.view: "seats/driver"
      - {id: charging, name: Charging, card: false, items: [{id: limit, name: Limit}]}
                                # a page that comes to show another node by itself (its doors opened by Nina's word) asks for it,
                                # model.askView("doors"): the shell moves page and menu together, only while its full page is up
  configure: driver             # the node of its menu that its own settings are on: Settings, Plugins has a button of its name. With
                                # launcher: false the menu is reached there alone; an IVI Core before 29 December 2026 refuses the two together
  # views: [{id, name, icon}] and default_view: of before, read as a menu of one level (the default view first, the root without a page)
  # menu_of: {plugin: agenda, under: "", id: timers, name: Timers, icon: timer}   # with launcher: false: its full page is a node of another's
                                # tree, under the node of that path (empty: the root); view_of of before is one under the root
  look: own                     # only of a look that was approved: below, the view's library
  one_face: "why"               # may say why nothing changes with the size: below, two faces
  presentations:                # at most one of each kind
    - {id: full, kind: full}                    # Panel.qml, or Simple.qml and Full.qml (below, two faces)
    - {id: card, kind: card, compact: true}     # Card.qml; compact, scene and focus: catalog/README.md
    - {id: pane, kind: pane, folded: stays}     # the same two; of a plugin with one, Pane.qml. In the left pane (system-ui/README.md). Folded away by a person it
                                                # `stays` so (a film, the radio) or `returns` by itself (navigation);
                                                # `on_full: fold`: it is folded away when the person opens a view that has all that is free,
                                                # and is back after it (the radio). Without it, it stays beside that view;
                                                # `priority: 1` (navigation, Android Auto) or `2` (a film, the radio): an opening never takes the left
                                                # window from one of the same priority or a higher one; without it, from nobody;
                                                # `reach: full`, of one that `stays`: it opens in the middle with all that is free, as one without a pane,
                                                # and has the left window by the person's swipe to the left (Climate, Cabin); to the right it is whole again;
                                                # `parked: true`: its picture is shown only while the car is known to be parked
system:
  folders: [run, state]   # its own to write in, only if it needs them (plugins/common/README.md)
  memory_mb: 96           # real memory its process may use, 8 to 1024; default 64. An image's plugin gets it so (plugins/tree.cmake)
  address_families: [netlink]  # beside unix, inet, inet6 and tipc, which every plugin has: netlink, the one; its program's unit opens it
  units:                  # its own systemd units (ivx_plugin's UNITS), each may open fewer families and never more than the plugin's,
    ivx-my-radio-obex.service:  # and those named here: netlink, bluetooth. Bluetooth only in an ivx-NAME-system package, of the car's bundle;
                                # only its own units: ivx-NAME.service, ivx-NAME-*, ivx-NAME@*
      address_families: [bluetooth]
  services:
    - {name: mpd, provided_by: image, audio: {role: Music}}
hosts: [api.example.org]  # every host it calls, "*.NAME" for all under it. Its page reaches these alone, by https, from IVI Core's next start on; nothing stops its process yet from calling another
settings:                 # needs the folder state; what they may be is in its model (plugins/common/README.md)
  - {key: step, label: "Count by", unit: km}
```

The platform's table, one file per service, `audio` only if it makes sound:

```yaml
name: mpd
unit: mpd.service
socket: unix:///run/mpd/socket
audio: {role: Music}
```

## A page that comes by itself

What a view says in its state map beside what its own QML reads, all optional; a shell that does not know a key lets it be:

| Key | |
|---|---|
| `visit` | the number of what is there now, for a plugin that shows what is connected to the car and goes again (Android Auto: a phone by its cable): above 0 and another for each, 0 while nobody is there. The System UI brings its page up once for each and takes it away at its end, its card is on Home only while it lasts, and Nina is told that nothing is there (`system-ui/README.md`) |
| `holds` | true: its page is not covered by one that comes by itself (a call that rings or runs) |
| `headline`, `advice`, `offer: {call, name}` | how it is, in a sentence and another, and an operation without arguments that a person may press: what Settings says of a plugin without a button in the bar |

They are the view's words, not the manifest's: a manifest with a key that an older IVI Core does not know is refused.

## Two roots, and what the image says of itself

The image's plugins are in `/usr/share/ivx/plugins`. A development image may also
have installed ones, in `/var/lib/ivx/plugins`; they are read only where
`/etc/ivx/platform.yaml`, a file of the image, says so. Without that file, or with
one that breaks a rule, only the image's are read, and stderr says why. A name the
image has is the image's: an installed plugin cannot stand in for it, even when the
image's own is refused. ivx-audiod reads the same two roots by the same code.

```yaml
build: agl-ivi-demo-qt-1        # the image's build
machine: x86_64                 # must be this one's
qt: 6.12.0                      # a view is built for exactly this version
facilities: [ivx-view/1, audio-focus/1]
plugins:                        # absent: nothing is installed here
  install: true
  listing: {repo: owner/name, commit: 0123456789abcdef0123456789abcdef01234567}
```

`kind: persona` is somebody who may stand in for Nina: files that she reads, with an `id` and
`provides: {persona: NAME}`, named `persona-NAME`. It has no view, system part, host or setting; Core lists it as ready and starts
nothing: one that comes, changes or goes needs no restart. `avatar: avatar.webp` names a plugin's small picture, which the settings page has at
`/-/avatar/PLUGIN`, and a person's large one at `/-/face/NAME/FACE` (`web/WebPages.cpp`);
`/-/face/nina/LOOK` is Nina herself, from her view's own frames (`--her-faces`, `/usr/share/nina/www/personas`). That page calls a plugin by its `view.title`, which the marketplace has too.

A refusal names its reason on stderr, and holds back only that plugin. `needs`
and `system.services` are checked at discovery and again at each activation.

## The view's library

A library with a node (`plugins/common/README.md`, `IVX_VIEW_NODE` in `plugins/common/ViewLink.h`), and in its resources
`/qt/qml/Tuner/View/` with a `qmldir`, `Panel.qml` and `Card.qml`, made of the elements of [`catalog/`](catalog/README.md): each root is a
`Content`, and Core draws the ground and the head around it. A root that is another `Item` with
`required property QtObject model` is shown as it is; `tests/catalog/lint.py`, in the gate, lets one in where the view says `look: own`: a look that the owner of the car's design approved.
The lint then leaves out its rules on colours, fonts and imports. A person looks after the rest: both upper corners stay free, 100 by 60.
A plugin with `settings` has a third presentation, `settings`, made by Core. `plugins/template` is a complete example;
the views of `tests/plugin/view` are Qt plugins that the tests' own node (`tests/plugin/Nodes.h`) loads in Theia's place. Give each
library its own `qt_add_resources` name: two of the same name in one CMake project share one file.

`model` has `state`, `link`, `available`, `revision` and `call(operation, arguments, answer)`, by the rules at the top of
`NodeModel.h`, and what the shell says: `typing`, `folded`, `room`, `view`, `mode`, `scheme`, and `askView(path)` (`HostModel.h`). A view is native code in the System UI's process: the interface is compatibility, not isolation.

### Two faces

**The plugin decides what it shows in the area it is given** (the owner, 25 December 2026). A plugin has one collapsed card and one
expanded view: simple in a third of the screen, the one thing that a person does there, large; full from two thirds on. Both ways to
have the two are right:

- two roots in `qml/`, `Simple.qml` and `Full.qml`, which Core exchanges by the pane's step: `Simple.qml` in a third, `Full.qml` from two
  thirds on, over the whole width the same one, wider;
- one root (`Panel.qml`, `Pane.qml`, or a page) that is given its area and chooses by itself, by its own width or by `model.room`.

`model.room` = `third`, `two_thirds` or `whole` is the step of the pane and not a number of pixels (`system-ui/LayoutManager.h`,
`roomOf`): the pane's first step is a third also beside a small Nina, where it is half; so is the middle that is left beside a pane.
When the room changes, the frame, the view node and the process stay. **A change of size loses nothing**: what is chosen or open is in
the node's state and in no root. A page is not loaded anew: it hears `ivx.room`. `one_face: WHY` in a `view` may say why nothing changes
with the size; nobody asks for it. `tests/catalog/lint.py [--plugin FOLDER]` refuses one of the two roots without the other, and a third
beside them. `show NAME full third` and `room NAME whole` in `tests/node-plugin/core_host.cpp` show each size without a shell, for its
three pictures.

`model.mode` = `day` or `night` is carried the same way (ivx-docs IVX-HMI-DAY): the System UI's word (`Registry::setMode`), told to
every plugin's model, to the catalog's `Look` in its engine, and to a page as `ivx.mode` with its "state" event; ivx.js puts it on the
page's root as `data-mode`, with `color-scheme` and the car's variables (`--ivx-bg`, `--ivx-text`, … in `web/ivx.js`). IVI Core
decides nothing of it. `mode day` in `core_host.cpp` shows it without a shell. With it every model has `model.scheme`
(ivx-docs IVX-HMI-VIEW §5, `Scheme.h`): the colours of that mode by ivx.js's roles (`bg`, `surface`, `line`, `text`, `muted`,
`accent`, `accentText`, `link`, `warn`, `shadow`, `clear` and Solarized's eight accents). A view with a look of its own draws with
them and writes no colour of its own, but in a picture; one that uses the catalog has them through `Look`.

## Panels that are a page

`view: {web: true}` in place of `qml`, `web-view/1` in `needs`, and a folder `web/` with `index.html` beside `plugin.yaml`: only for a
plugin that is a node. Its view library stays, with no QML in it: it turns the plugin's messages into the state. Core (`web/`, with Qt
WebEngine) shows the page in the native Frame, card and full, `?kind=` says which. Where only one of the two is a page, the view keeps its
`qml`, and that presentation says it: `{id: full, kind: full, web: true}`; the rest is the same. A page's compact
card may have one button of Core's at the end of its line, and then stands over the line: `ivx.look({act})`, `web/ivx.js`.

- `view: {web: true, moves: true}`: one page for the card, the opened panel and the pane. It is not loaded anew when the plugin is shown in
  another of them: `ivx.kind` changes, with the event `state`, and what plays goes on. Only for a page that takes that. Shown nowhere it is hidden.
- `ivx-card://NAME/FILE` is that plugin's `web/FILE`, answered in the process: no socket. Of the network a page, and a frame of such
  a host in it, reaches its plugin's `hosts` by https; every other address is blocked before it leaves the process, and a page reaches no other
  plugin's. `IVX_PAGES_ADDRESS` (https://…, or http://localhost:… as Nina Live's own page) is what such a frame gets as its Referer, by which YouTube asks who shows it. Where it is not set, no host is reached and `ivx.named` is false. Nothing of a page is kept.
- Each request that a page is refused is one line in the log, `the page NAME asked for SCHEME://HOST: refused`, without the rest of the address; past 20
  in a minute they are counted, each page for itself. A `file:` address is refused by the engine before that, in a message of its own.
- The engine is told the hosts of all plugins as it starts and connects to no other, whatever asks: a `preconnect`, WebTransport and WebRTC are no requests that
  could be refused one by one. When `QTWEBENGINE_CHROMIUM_FLAGS` names a proxy already, no page is shown: that one would undo this. So the hosts of a plugin that is installed while Core runs are reached from Core's next start; a bundle restarts it. Within the
  hosts of all plugins such a connection, which is no request, is not told apart by page. No other name is looked up either.
  `tests/node-plugin/own/counter_probe.cpp` tries all ways out; `scripts/probe-pages` runs it with a network interface, without which WebRTC does not begin, and as the resolver.
- `<script src="/-/ivx.js"></script>` first: `ivx.state`, `available`, `link`, `typing`, `folded`, `room`, `view`, `mode`, `kind`, `seen`, `named`, the event `state`,
  `ivx.call(operation, arguments)`, `ivx.look({line, standIn})` for the line in the Frame's head; all of it at the top of `web/ivx.js`. A `<select>` opens its list in the page: the engine's own is not in the window's picture. A card is as high as its `body`; a full one has the room there is and scrolls by itself.
- `{kind: settings, page: settings.html}`: the car's settings page, a whole one. It has all the room of the Settings page, the only one there, and
  `ivx.js` and `nina.js` (of a card that Nina serves) run before it begins, with `before: FILE` a file of the plugin's own too: so a finished page that
  knows nothing of the car can be shown and nothing in it be changed. It alone
  may ask for what another plugin declares in `settings` (`ivx.call("settings_of", {name, set})`), and, where one's settings are a node of its own
  menu (`view.configure`), has that node's name (`panel: {name}`) and has it opened (`{name, open: true}`: `{done}`). Of a plugin without a button in the bar (`view.launcher: false`) and without such a node it has the
  `state` too, and may call what that page may, without arguments (`{name, call: OPERATION}`): so Settings says how the Google account is, and of any other its `headline` and `advice`, with a button
  for what it offers (`offer: {call, name}`). Of one with such a node nothing of its state goes out but `in_settings`, if it says that: one
  line to stand beside the button. And it hears `point` when Configure is pressed elsewhere.
  Its plugin may have a `menu` with `launcher: false`: the top bar's Settings has it. `ivx.view` says which node is shown, and `ivx.look({view})` asks for one.
- A card that Nina serves (`served_by: nina`) as a page of Nina Live's: `<script src="/-/nina.js"></script>` next, and her modules find the
  way to her panel that `nina-port.js` asks for. It goes over ivx's `nina_page` messages (`plugins/common/PageView.h`); Core reads none of the JSON.
- A mouse on a page is a finger: held and moved it scrolls, as on a native panel.
- All pages are in one renderer; YouTube's player, from outside, has one of its own, with a
  bound of 500 MiB: when it is ended, the page that may have it is loaded again. When it ends, each is loaded again; the third time within a minute a page stays
  away, says so and has "Start again". Core ends the renderer when it has more than 200 MiB of its own (`RssAnon`, looked at each second);
  what it shares with the engine's other processes, drawn pictures above all, is not counted.
- A build without the engine offers no `web-view/1`, and refuses such a plugin by that name. The rest runs.

`plugins/generate plugins/NAME --id N --web` starts such a plugin. `tests/node-plugin/own/counter_page.cpp` tries all of it.

## Tests

```sh
scripts/bazel test --lockfile_mode=error //tests/plugin/... //tests/lifecycle/... //tests/node-plugin/...
python3 ivi-core/mutate.py     # by hand: each rule reverted must fail its test
```

`tests/plugin/Nodes.h` is IVI Core's node without Theia: it loads a test's view library, and the test tells the state as the plugin would.
