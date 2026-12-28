# settings

Nina's settings, id 16: Nina Live's own settings page, as Nina Qt shows it (`ivi-core/README.md`, "Panels that are a page"). Nina serves it: the node that
answers is in her process, and what the page asks (`/api/state`, `/api/do`) goes to it as it is, over ivx's
`nina_page.art`. The tests have a stand-in; `scripts/with-nina settings` tries it with hers.

| Written by hand | What |
|---|---|
| `web/` | `web/live/` is Live's page and all it asks for, not a byte changed (NOTICE; `live.sha256`, and a test compares). `car.js` is put in before the page begins: her transport with the plugins of this car as data, and one style that hides Live's tabs and what only a host has |
| `apps/SettingsView/impl/` | nothing of its own: `plugins/common/PageView.h` |
| `apps/SettingsPlugin/impl/` | the stand-in for Nina's node, for the tests |

**Nothing of ours draws, hides or moves a part of a card.** What the car lacks is answered in the card's own line ("not in the car yet"). The page has
the whole panel and scrolls by itself. Which of Live's cards stay is Nina Qt's list (`nina-qt/qt/qml/SettingsWeb.qml`) without Her models: plugins, who is here, Nina, the
sound bubble, and a plugin's own card of settings.

The cards stand in three groups, one at a time, the menu of the top bar's Settings (`menu` in `plugin.yaml`, `Groups` in `car.js`; the owner,
29 December 2026): **Nina** has all about the person and the setup, Google's settings with it; **System** the car's own, day and night and its
software; **Plugins** the marketplace's list and every other plugin's card of settings. Configure on a plugin's row leads to its card, in whichever group that is.

One card is the car's own and not Live's: `ivx-software-card`, after Live's, the car's software and its update (IVX-PLT-UPD v0.1, §6).
`car.js` puts it there; it asks Nina `/api/software` through her transport as Live's cards ask her, and she asks Theia's UCM. IVI Core
is not on the path. The stand-in answers it as she does, and the test moves its steps.

The plugins of this car, asked of IVI Core over its port (`plugins/common/CarPluginsCard.h`, ivx `manifests/ivi_core.art`), are entries of Live's own
list. In a car without a marketplace they are `builtin`. With one (`market/README.md`) they have Live's own buttons: Install for what the signed listing offers,
Upgrade, Uninstall, and Restart for one that has stopped, does not answer or is not taken by Nina: a plugin that runs well has none, nor does an
install or an upgrade need it; a plugin that belongs to the car (`removable: false`) is one that "ships with her", without Uninstall. The switch for on and off
says "not in the car yet". What is pressed goes to IVI Core with the plugin's name, and from there to `ivx-plugind`; what came of it is said in the card's line. A plugin names its branch in its `plugin.yaml`, in Live's words (`category: services/information`); one that names none is under
Services when it has `hosts`, else under Skills. What a plugin declares in `settings` is a card of Live's own (`market.settings`), whose fields are her
switch for on and off, else text: a number, one of the names it lists, typed when the car is parked.

DEVELOPMENT DOOR. A second marketplace typed in Settings is a tool for an attacker who reaches the screen or the shell's socket: it
points the car at a server of their choosing. It is safe only while every package must still be signed by the fleet's release key.
Remove the request, the stored file and the Settings path before any car goes to a person (owner, 27 Dec 2026). Where the car's
marketplace has it (`market/README.md`, built with `-DIVX_MARKET_DEV_SOURCE`, here too), Live's Add with an `http(s)://` address sets it,
through IVI Core's `Source` (`market_source`), and it stands in the card's list of marketplaces beside `ivx`, with Remove. Anything else
that is added is refused as before.

To take a later page of Live's: copy the files, write `live.sha256` anew (`cd web/live && find . -type f | LC_ALL=C sort | xargs sha256sum`) and the commit in NOTICE.

The rest is generated: `plugins/generate plugins/settings`.
