# IVI Core

One registry, two kinds of entry. A fixture feature (`features/radio`) is a
generated package whose backend is Core's child process. A plugin is an installed
Nina plugin with a Qt view (IVX-HMI §19); its module runs in a plugin host that
the platform owns. Core connects to that host and never starts or stops it.

| File | What |
|---|---|
| `Yaml` | one YAML document as JSON, strictly |
| `Plugin` | `plugin.yaml`, the platform's table, and whether this device can run a plugin |
| `PluginModel` | the link to the plugin host, and what the view's QML gets as `model` |
| `Registry` | discovery, states, generations, the view's library and its items |

## An installed plugin

```
/usr/share/ivx/plugins/web-radio/plugin.yaml
/usr/share/ivx/plugins/web-radio/view/x86_64/libweb-radio-view.so     (or aarch64)
/etc/ivx/services.d/mpd.yaml                                          the platform's
/run/nina-plugins/web-radio/ui.sock                                   its host's
```

```yaml
name: web-radio                 # the directory's name
targets: [ivx]                  # without ivx: skipped
needs: [ivx-view/1]
module:
  routes: [/ui/state, /ui/play] # or {path: ..., ...}
  limits: {call_ms: 2000}       # 1 to 60000, default 2000
view:
  title: Internet radio         # shown in the launcher
  library: libweb-radio-view.so
  qml: WebRadio.View            # the module in the library's resources
  icon: radio
  order: 40                     # default 100
  launcher: true                # default; needs a full presentation
  presentations:                # at most one of each kind
    - {id: full, kind: full}                    # Panel.qml
    - {id: card, kind: card, region: media}     # Card.qml
  ui: [/ui/play]                # what the view may call
system:
  services:
    - {name: mpd, provided_by: image, audio: {role: Music}}
```

The platform's table, one file per service, `audio` only if it makes sound:

```yaml
name: mpd
unit: mpd.service
socket: unix:///run/mpd/socket
audio: {role: Music}
```

A refusal names its reason on stderr, and holds back only that plugin. `needs`
and `system.services` are checked at discovery and again at each activation.

## The view's library

A Qt plugin with the IID `org.ivx.hmi.View/1` and the metadata
`{"plugin": "web-radio"}`, and in its resources `/qt/qml/WebRadio/View/` with a
`qmldir`, `Panel.qml` and `Card.qml`. Each root is an `Item` with
`required property QtObject model`. `tests/plugin/view` and the `view()` function
in `tests/plugin/CMakeLists.txt` are a complete example. Give each library its own
`qt_add_resources` name: two of the same name in one CMake project share one file.

`model` has `state`, `link`, `available`, `get(route, answer)` and
`post(route, body, answer)`; the rules are at the top of `PluginModel.h`. A view is
native code in the System UI's process: the interface is compatibility, not isolation.

What Core expects of the plugin host: the headers of `GET /ui/events` sent at once
(Core reads the state only after them, and gives up after 3 s), and each event one
`data:` line, as `nina-plugin-host` sends it:

```
data: {"kind":"radio_state","data":{"start":"mxz6elf4","revision":1,"state":"stopped"}}
data: {"kind":"plugin_restarted","data":{"count":1,"why":"..."}}
```

`data` is the whole `/ui/state` document, with `start` and `revision`; its `kind` is
the module's own word. After `plugin_restarted` Core reads the state again. Any other
event is ignored.

## Tests

```sh
scripts/bazel test --lockfile_mode=error //tests/plugin/... //tests/lifecycle/...
python3 ivi-core/mutate.py     # by hand: each rule reverted must fail its test
```

`tests/plugin/fake_host.cpp` is a plugin host that does what its stdin says.
