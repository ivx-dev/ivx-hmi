# Agenda

What is coming, id 13, as Nina Live's own list on a page (`ivi-core/README.md`, "Panels that are a page"): events, tasks, timers and
routines in one list by time. On Home the next three. Without a calendar in the car it says so, and has timers and routines alone.

Opened, it has three views too, its buttons in the top bar's ellipse (`views` in `plugin.yaml`, ivx-docs IVX-HMI-BAR), and the pages
of Timers and Routines beside them: her calendar (a week, a month, the coming weeks), her to-do list and her notes, Live's own panels
(`nina-calendar-card`, `nina-tasks-card`, `nina-keep-card`), opened by `ivx.view` (`calendar`, `todo`, `notes`); with none, its own
list. The page has no buttons of its own for them. What they ask goes to her node as it is, over ivx's `nina_page.art`:
`calendar_read`, `calendar_add`, `tasks_read`, `task_add`, `task_done`, `notes_read`, `note_add`, `note_remove`. What she does not
answer yet the page says in one sentence. What is typed into is there only while the car is known to be parked.

**Nina serves it** (`served_by: nina` in `plugin.yaml`): the node is in her process, and the plugin has a view and no process.
Its model is Nina's to change and has its home in ivx (`manifests/nina_agenda.art`).

| Written by hand | What |
|---|---|
| `web/` | the page: it makes Live's `view` event of her node's state, and passes on what the three panels ask. `web/live/` is Live's, unchanged (NOTICE) |
| `apps/AgendaView/impl/` | her node's messages as the page's state |
| `apps/AgendaPlugin/impl/` | **for the tests only**: a stand-in for her node. No image has it (`SERVED` in `CMakeLists.txt`) |

The rest is generated: `plugins/generate plugins/agenda`. `//tests/node-plugin:agenda_test` is the general check and
`agenda_page_test` the page's own, both with the stand-in.
`scripts/with-nina agenda` is the page with her own node.
