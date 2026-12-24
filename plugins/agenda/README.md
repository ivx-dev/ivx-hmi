# Agenda

What is coming, id 13, as Nina Live's own list on a page (`ivi-core/README.md`, "Panels that are a page"): events, tasks, timers and
routines in one list by time. On Home the next three. Nothing on it is pressed, as on Live's. Without a calendar in the car it
says so, and has timers and routines alone.

**Nina serves it** (`served_by: nina` in `plugin.yaml`): the node is in her process, and the plugin has a view and no process.
Its model is Nina's to change and has its home in ivx (`manifests/nina_agenda.art`).

| Written by hand | What |
|---|---|
| `web/` | the page: it makes Live's `view` event of her node's state. `web/live/` is Live's, unchanged (NOTICE) |
| `apps/AgendaView/impl/` | her node's messages as the page's state |
| `apps/AgendaPlugin/impl/` | **for the tests only**: a stand-in for her node. No image has it (`SERVED` in `CMakeLists.txt`) |

The rest is generated: `plugins/generate plugins/agenda`. `//tests/node-plugin:agenda_test` is the general check and
`agenda_page_test` the page's own, both with the stand-in.
