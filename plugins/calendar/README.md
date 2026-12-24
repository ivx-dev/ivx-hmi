# Calendar

Nina's calendar, id 18, as Nina Live's own card on a page (`ivi-core/README.md`, "Panels that are a page"): a week, a month or the coming
weeks, and + for an event, which is there only while the car is known to be parked. Nothing on Home: what comes next is the Agenda's.

**Nina serves it** (`served_by: nina`): the page asks her node as Live's asks her panel (`/api/do` with `calendar_read` and `calendar_add`), over
ivx's `nina_page.art`; the days come as her event `calendar`.

| Written by hand | What |
|---|---|
| `web/` | the page. `web/live/` is Live's, unchanged (NOTICE) |
| `apps/CalendarView/impl/` | nothing of its own: `plugins/common/PageView.h` |
| `apps/CalendarPlugin/impl/` | **for the tests only**: a stand-in for her node. No image has it |

The rest is generated: `plugins/generate plugins/calendar`.
