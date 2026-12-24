# settings

Nina's settings, id 16, as Nina Live's own cards on a page (`ivi-core/README.md`, "Panels that are a page"). Nina serves it: the node that
answers is in her process, and what the page asks (`/api/state`, `/api/do`) goes to it as it is, over ivx's
`nina_page.art`. The tests have a stand-in; `scripts/with-nina settings` tries it with hers.

| Written by hand | What |
|---|---|
| `web/` | the page, first on the Settings page (`presentations: [{kind: settings}]`): which of Live's cards are on it. `web/live/` is Live's, unchanged (NOTICE) |
| `apps/SettingsView/impl/` | nothing of its own: `plugins/common/PageView.h` |
| `apps/SettingsPlugin/impl/` | the stand-in for Nina's node, for the tests |

The Plugins card is Live's one: `page.js` adds the plugins of this car, asked of IVI Core over its port (`plugins/common/CarPluginsCard.h`,
ivx `manifests/ivi_core.art`), to what Nina says of herself, in the fields and branches of Live's rows. A plugin names its branch in
its `plugin.yaml`, in Live's words (`category: services/information`); one that names none is under Services when it has `hosts`,
else under Skills. Its `description` is the line under its name. What the car cannot do from there (install, switch off) has no button.

The rest is generated: `plugins/generate plugins/settings`.
