# Timers

Nina's timers, id 12, as Nina Live's own list on a page (`ivi-core/README.md`, "Panels that are a page"): what each is for, and the
time that is left, counted down; or how it comes back. It has no launcher and no card on Home: its page is Agenda's fourth view
in the top bar (`view_of` in `plugin.yaml`, ivx-docs IVX-HMI-BAR). Nothing on it is pressed, as on Live's: a timer is set and
cancelled by asking her.

**Nina serves it** (`served_by: nina` in `plugin.yaml`): the node is in her process, and the plugin has a view and no process.
Its model is Nina's to change and has its home in ivx (`manifests/nina_timers.art`).

| Written by hand | What |
|---|---|
| `web/` | the page: it makes Live's `view` event of her node's state. `web/live/` is Live's, unchanged (NOTICE) |
| `apps/TimersView/impl/` | her node's messages as the page's state |
| `apps/TimersPlugin/impl/` | **for the tests only**: a stand-in for her node. No image has it (`SERVED` in `CMakeLists.txt`) |

The rest is generated: `plugins/generate plugins/timers`. `//tests/node-plugin:timers_test` is the general check and
`timers_page_test` the page's own, both with the stand-in; `scripts/with-nina timers` has her real node.
