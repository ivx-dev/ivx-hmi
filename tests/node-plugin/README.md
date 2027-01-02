# Plugins with all the processes they live among

Theia's supervisor, the plugin's process, `ivx-audiod` on the simulated graph, IVI Core with the view and, if wanted, the
real Nina: each a process of its own, at the product's addresses, in a network namespace of its own.

## For a plugin

One line in `BUILD.bazel`, and no code:

```python
node_plugin("web_radio", "WebRadio", nina = True)      # its package, the scaffold's name of its node
```

It needs in the plugin's module: `//:NAME.tar` (`plugin_folder`), `//apps/<Node>Plugin/main:<package>` and
`config/<package>.json`, exported.

| | `plugin_check.cpp`: what holds for every plugin |
|---|---|
| PL-01 | the supervisor starts it, within 1 GiB of address space |
| PL-10 | its process has a system bus of the test's own, with nothing on it (`DBUS_SYSTEM_BUS_ADDRESS`): no plugin under test reaches the machine's bus |
| PL-02 | it attaches to IVI Core, and each of its presentations shows its state |
| PL-03 | killed: another process comes, attaches, and the view shows the new one's state |
| PL-04 | it hangs: the supervisor sets another in its place |
| PL-05 | IVI Core is killed: the plugin goes on, and the new Core shows it |
| PL-06 | its view is unloaded, the library with it, and loaded again |
| PL-08 | if it declares `settings`: each is set from the view and is there after a crash; a wrong value is refused by name; a broken file stops nothing |
| PL-07 | an orderly end within 1 s, and nothing left to go on with (`Kept`) |
| PN-01 | it attaches to Nina, and its `prompt.md` is in her prompt |
| PN-02 | killed: she lets go of it and has the new one |
| PN-03 | she is killed: the plugin goes on and attaches to the new one |

```sh
scripts/bazel test --lockfile_mode=error //tests/node-plugin/...    # PL, for each plugin
scripts/with-nina web_radio                                         # PL and PN; builds her, reads the folder as she does
```

The plugin has what its `plugin.yaml` names and nothing else: its system parts stand in the platform's table, and only
its folders exist. No system part runs: a plugin has to live without them.

## What only this plugin does

`own/<package>.cpp`, and `own/<package>_nina.cpp` with Nina, are found by their names. `Rig.h` does the rest:

```cpp
Rig rig(argc, argv);
auto& radio = rig.plugin("web-radio");
radio.env["IVX_MPD_SOCKET"] = rig.root + "/mpd";        // a stand-in of the test's own
CHECK(rig.start());
CHECK(rig.show(radio, "full") && rig.core->press("web-radio", "web-radio.play"));
CHECK(rig.kill(radio));                                 // SIGSTOP as second argument: it hangs
rig.audio->tell("call 60000");                          // the car takes the sound (audiod/fixture.cpp)
rig.ask("stop the radio", "radio_work", R"({"what":"stop"})", "refused");   // Nina's tool, as her voice calls it
```

To try sentences by the hundred, `if (rig.driven()) return 0;` after `attached(1)` hands all of it to a command of
yours, for as long as you say; it finds `NINA_HOME`, `NINA_SOCK`, `NINA_TRY` and `RUN` in its environment, and no other
variable of your shell. The radio and the news have it:

```sh
DRIVE=/path/to/count.sh DRIVE_SECONDS=3600 scripts/with-nina web_radio
```

`own/NAME_judge_nina.cpp`, and the other tests that `judged` in `scripts/with-nina` names, run with a judge of the plugin's deeds in her core: nina-car's stand-in `steward`, in a bench build of
her (`-judge`, which no product has), with the vehicle's stand-in to say who sits where. `test_air`'s has the driver's zone,
which goes on whoever sits in the rear, and the rear's, which does not.

`own/counter.cpp` also makes its plugin fail until the supervisor gives it up (CO-04) and starts it again from IVI Core
(CO-05). In the rig, as in the image, each plugin is in a group of its own with `on_limit: stop_group`, and its node's
address in the entry (`nodes`) is what IVI Core finds it by.

A stand-in for a system part goes into `FAKES` in `BUILD.bazel`; `beside` names plugins that run next to it.

`mutate.py` puts faults in, one at a time, that these tests must see. `tdb_check.py` reads the radio with Theia's `tdb`.

## A plugin outside

A plugin in a repository of its own runs the same rig, from its pin of ivx-hmi: the general check and the host of IVI Core
(`:rig`) as they are built here, and its own checks built as this tree's are (`own_checks`). Its views are held to the car's
palettes as this tree's are (`//tests/theme:plugin_look.bzl`), and its `plugin.yaml` to the schema (`//tests/protocol:native`).
In its `tests/BUILD.bazel`, for a plugin `example` whose process is `ExamplePlugin`:

```python
load("@ivx_hmi//tests/node-plugin:plugins.bzl", "node_plugin", "own_checks")
load("@ivx_hmi//tests/theme:plugin_look.bzl", "plugin_look_test")
load("@rules_shell//shell:sh_test.bzl", "sh_test")

own_checks(name = "own", srcs = glob(["own/*.cpp"]), fakes = ["//standin:FakeService.h"])

node_plugin("example", "Example", nina = True)

plugin_look_test(name = "look_test", plugin = "example", views = "//:view_files", allow = "look.allow")

sh_test(
    name = "schema_test",
    srcs = ["@ivx_hmi//tests/plugin:run.sh"],
    args = ["$(rootpath @ivx_hmi//tests/protocol:native)", "$(rootpath @ivx_hmi//protocol:plugin.schema.json)", "$(rootpath //:plugin.yaml)"],
    data = ["//:plugin.yaml", "@ivx_hmi//protocol:plugin.schema.json", "@ivx_hmi//tests/protocol:native"],
)
```

`@example` is the plugin's own module there; IVI Core links the screen's node, so that module also overrides `screen` from the
same commit as `ivx_hmi` (`strip_prefix = "plugins/screen"`, MODULE.bazel). What the rig offers outside (`:rig`, `:rig_headers`,
`:rig_core`, `CMakeLists.txt`, the theme's and the schema's checks) is `testonly`: no package and no plugin can link it.
`protocol/` and `plugins/INTERFACE` say nothing of it. By hand with Nina, from a checkout of ivx-hmi:
`scripts/with-nina example /path/to/its/repository` runs its `//tests:example_with_nina` (and its own, as here) there.

On GitHub its repository calls `.github/workflows/plugin.yml`, which runs all this, its manifest's check, `scripts/nina-check` and `plugins/generate`
against one commit of ivx-hmi.

A plugin whose process systemd starts (plugin.cmake's `UNITS`) also checks its units against its `plugin.yaml`, as an image's
build of it does, with `//plugins:units.bzl`:

```python
load("@ivx_hmi//plugins:units.bzl", "plugin_units_test")

plugin_units_test(name = "units_test", plugin = "example", manifest = "//:plugin.yaml",
                  units = ["//:ivx-example.service"], families = ["netlink"])
```
