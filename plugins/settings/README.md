# settings

The car's settings, id 16: a page of the car's own (the owner, 29 December 2026), wide and low as the middle of the screen is: the subjects of a group on the
left, one of them open beside them, and what is a list flows sideways. Nina serves it: the node that answers is in her process, and what the page
asks of her (`/api/state`, `/api/do`, `/api/prefs`, `/api/software`, `/api/appearance`) goes to it as it is, over ivx's `nina_page.art`. The tests have a stand-in;
`scripts/with-nina settings` tries it with hers.

| Written by hand | What |
|---|---|
| `web/settings.html` | the page and its whole look; every colour is `ivx.js`'s |
| `web/page.js` | what is open, drawing, the dial, typing, the knob of the sound bubble; `Groups` says which subjects are whose |
| `web/data.js` | what is known and asked, of Nina and of IVI Core, with no word of how it looks |
| `web/hers.js`, `web/plugins.js`, `web/system.js` | the subjects of each group: `there`, `view` and what a press does; `web/parts.js` what they are made of |
| `web/live/` | Nina Live's own settings page and all it asks for, not a byte changed (NOTICE; `live.sha256`, and a test compares). The car does not show it: it is what ours is compared with |
| `apps/SettingsView/impl/` | nothing of its own: `plugins/common/PageView.h` |
| `apps/SettingsPlugin/impl/` | the stand-in for Nina's node, for the tests |

**What Live's cards have, this page has.** `tests/node-plugin/drift.py` reads the actions and preferences of Live's cards in `web/live/` and finds each in our page, or
in its own list of what the car has not, with the reason. A later copy of Live's that brings a new one fails that test, by its name.

**A control is there only if it works.** Nina says in her state which actions she takes (`does`); a subject without any is not there, nor is a part
of the system that Nina does not answer for. A plugin has a switch only where the car says `off` of it, Yes or No.

The groups are the menu of the top bar's Settings (`menu` in `plugin.yaml`): **Nina** has all about the person, Google's settings with them; **Plugins** the
Marketplace, what can be updated, and what is installed, by its kind; **System** day and night and the car's software. In a window without that menu
(Nina Qt on a desktop) they all stand in one column. Configure on a plugin leads to its settings, in whichever group they are.

**Its size.** All is in `rem`, and `settings.html` says once how large one is, from the place the page has: a place of 960 x 338, the middle at 1280x400, has letters of 18 px and
targets of 48 px at the least, one of 1920x720 all half as large again. Beside a pane the subjects are their signs. The test measures every subject, by day and by night,
in five places.

**The dial and what is beside.** A row scrolls as the engine scrolls it and stops at a whole tile; a sign at its edge says that there is more. The right dial goes along the row,
or down what is longer than the card, and past the end to the next subject.

**Typing** is for a parked car. The keys take the lower half of the screen, so the field that is typed in stands alone at the top with its button meanwhile.

The plugins of this car, asked of IVI Core over its port (`plugins/common/CarPluginsCard.h`, ivx `manifests/ivi_core.art`), are tiles of their kind: the first word of a
plugin's `category` when it is `services`, `skills` or `persons`, the car's for its own (`navigation`, `phone`, `cabin`, `climate`, `management`), and a skill for any other, so that none is
left out. Each has its picture (`avatar`), or the sign of its kind on a ground of its own. What the marketplaces (`market/README.md`) have and the car has not is in **Marketplace**, of every kind, with
Install; "Add plugins" leads there. Every plugin opened has the same at its head: Test, or Restart when it has stopped, does not answer or is not taken by Nina; On and Off (`plugin_switch`: off it
stays installed); Update; Uninstall, which is asked twice. What comes with the car (`removable: false`) has neither the switch nor Uninstall. What is pressed goes to IVI Core with the plugin's name, and from
there to `ivx-plugind`; what came of it is said at the plugin.

Marketplace and Updates, opened, ask for the list anew (`market_refresh`), once in three minutes at the most, and show the old one meanwhile; within them they show what the car has by now, and another address is asked at once. Their head says how old it is, or why no
newer one came. The marketplace does not tell when it was last asked, so the age is as this page saw it.

Google has a subject among Nina's: the person's account, as the plugin says it (`settings_of` has its `state` and may `call` what its page may, ivi-core/README.md).
What a plugin declares in `settings` is a switch, a number, one of a list or a field; one that names a node of its own menu in `view.configure` has a
button that opens that node, and the top bar's Settings leads back.

The software is the car's own (IVX-PLT-UPD v0.1, §6): the page asks Nina `/api/software`, and she asks Theia's UCM. IVI Core is not on the path. The stand-in
answers it as she does, and the test moves its steps.

DEVELOPMENT DOOR. A second marketplace typed in Settings is a tool for an attacker who reaches the screen or the shell's socket: it
points the car at a server of their choosing. It is safe only while every package must still be signed by the fleet's release key.
Remove the request, the stored file and the Settings path before any car goes to a person (owner, 27 Dec 2026). Where the car's
marketplace has it (`market/README.md`, built with `-DIVX_MARKET_DEV_SOURCE`, here too), Sources (a button of the Marketplace) has a field for an `http(s)://` address, which goes
through IVI Core's `Source` (`market_source`), and then stands there with Remove. Elsewhere there is no such field.

To take a later page of Live's: copy the files, write `live.sha256` anew (`cd web/live && find . -type f | LC_ALL=C sort | xargs sha256sum`) and the commit in NOTICE, and do what `drift.py` names.

The rest is generated: `plugins/generate plugins/settings`.
