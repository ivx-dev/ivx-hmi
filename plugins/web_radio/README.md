# web_radio — a Theia plugin

`WebRadioPlugin` is a process of its own. `WebRadioView` is a node in a shared library, which another
process loads while it runs (`theia::runtime::NodeLibrary`) and unloads again.

| File | |
|---|---|
| `system/web_radio/*.art` | the model: messages, the two nodes, their addresses |
| `apps/*/impl/` | yours: handlers, state, `WebRadioView_library.hh` (what happens at the load and the unload), and the build of your own sources and dependencies |
| `apps/*/lib`, `main`, `library` | generated |

```sh
source setup_local.sh
theia init --kind plugin --name web_radio      # after a change of the model, or a fresh clone
bazel build //apps/...                      # apps/WebRadioView/library/libWebRadioView.so and the process
bazel build @pero_theia//platform/runtime:node_host @pero_theia//platform/supervisor/main:supervisor
python3 test/try_plugin.py                  # both, a supervisor and a host, in a network of their own
```

**The library fits one build of Theia's runtime only.** A process with another refuses it and
names both ids, so build it anew with every update of Theia. What else it shares with the
process (Qt, a common library) goes into `THEIA_CONSUMER_ID` in `WebRadioView_library.hh`.

Dependencies of the library must not link `//platform/runtime:runtime`, only
`:node_library_headers`, and need `-fno-gnu-unique`. The build checks both.
