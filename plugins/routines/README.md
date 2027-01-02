# Routines

What Nina does by herself when its moment comes, id 14, as Nina Live's own list on a page (`ivi-core/README.md`, "Panels that are a
page"): each routine's name, when it starts, what it does and when it last ran. It has no launcher and no card on Home: its page is
Agenda's fifth view in the top bar (`view_of` in `plugin.yaml`, ivx-docs IVX-HMI-BAR).

As on Live's: a press turns one on or off, a second press on Remove within three seconds forgets it, and her own sentence stands in
its row when it was not done. A routine is made and changed by asking her.

**Nina serves it** (`served_by: nina` in `plugin.yaml`): the node is in her process, and the plugin has a view and no process.
Its model is Nina's to change and has its home in ivx (`manifests/nina_routines.art`).

| Written by hand | What |
|---|---|
| `web/` | the page: it makes Live's `view` event of her node's state, and her node's `Press` of Live's buttons. `web/live/` is Live's, unchanged (NOTICE) |
| `apps/RoutinesView/impl/` | her node's messages as the page's state |
| `apps/RoutinesPlugin/impl/` | **for the tests only**: a stand-in for her node. No image has it (`SERVED` in `CMakeLists.txt`) |

The rest is generated: `plugins/generate plugins/routines`. `//tests/node-plugin:routines_test` is the general check and
`routines_page_test` the page's own, both with the stand-in; `scripts/with-nina routines` has her real node.
