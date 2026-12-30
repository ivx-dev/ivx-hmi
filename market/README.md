# market

`ivx-plugind`: what the System UI asks to install, update or remove a plugin of the car (IVX-HMI §19.1). It runs as root, and the shell does
not. systemd starts one for each connection (`Accept=yes`), so that none runs in between, and none is stopped when the shell starts anew with
the new plugin.

One line of JSON in, one out:

| Asked | Answer |
|---|---|
| `{"do": "now"}` | `{there, valid, plugins: [{name, category, about, removable, version, why, avatar, title}], doing, last}`; asks no network. `version` is the one that can be installed; empty: `why` says why none |
| `{"do": "refresh"}` | the ground station is asked again |
| `{"do": "install", "name": NAME}` | the newest version that fits, where the car has none or an older one |
| `{"do": "remove", "name": NAME}` | the plugin and what it kept |
| `{"do": "off" \| "on", "name": NAME}` | switched off, it stays installed and what it kept stays; also while the car drives |

All but `now` answer `{done, said}`; `said` is for the person. **A request has a plugin's name and nothing else**: no address, no version, no path.
Only root and the shell's user are answered (the socket's mode, and the peer's own uid).

## Where plugins come from

**From the ground station's depot** (theia-depot, `docs/depot.md`): what the fleet's operators released, or gave this car on trial. The car's own token is needed for it and never
leaves the updater's helper, `/usr/libexec/ivx-update/station` (meta-ivx-emu), which root runs with one line, `GET /depot/v1/…`. It prints the HTTP status and then the answer; of a
file a link for ten minutes, and `ca FILE` where the station's certificate is pinned: then that alone counts. `Station.cpp` is all that knows of it.

- The catalogue is kept in `depot.json`. It is nobody's signature, and may be wrong or hostile: an entry that is not as it must be is passed over, no word of it is a path that is not looked at first,
  words are cut to size, and an answer that cannot be read changes nothing. What is offered last stays offered while the station does not answer.
- A package is loaded by such a link from where the file ends (`Range`), by a new link after each break, for as long as something comes. Its size and SHA-256 find a broken load.
- `state: withdrawn` with `remove: true` takes a plugin out of the car at the next look: exactly that version, only what a person added, only where the installed `plugin.yaml` lets it go, and only while
  the car is parked. **What is missing in an answer stays.**
- What goes wrong is told in one sentence: "the ground station doesn't answer", "this car is not signed in to its ground station", "the ground station's certificate is not trusted", "the ground station does not
  serve this car", "the ground station's answer cannot be read".
- The look once a day, and the first after a start, come at a random time within a quarter of an hour, so that a fleet does not ask at once.

There is no other marketplace. While the depot has never answered, and the station says 404, the helper does not know the request, or there is none, "this car has no marketplace"; once it has answered,
its `depot.json` is there, and what goes wrong is told as above.

**Maps, and whatever else a part of the car loads itself**: `ivx-plugind --assets KIND --user USER`, behind a socket of that part's own, answers `{"do": "catalog"}` with `{done, assets}` (as the depot says them) and
`{"do": "link", "name", "version", "file"}` with `{done, url, ca}` (`ca`: the certificates in PEM, or empty), and nothing of the plugins. Refused: `{done: false, why, said}`, `why` one of `no_depot`, `not_offered`, `refused`.
Navigation's socket comes with Navigation, for its user alone. Nothing of it is logged: a map's name says where a car is driven.

## What decides

- **Whose a file is says `ivx-bundle`** (meta-ivx-emu, the update module): each package is a Mender artifact signed by the release key, checked by
  Mender's own tool against the keys of the car's security zone. No code here looks at a signature.
  It is told which plugin and version was asked for, and refuses another one's package. It also refuses a version below the highest that the car ever ran; `ivx-bundle highest` says these
  (`NAME VERSION`, a line for each plugin), and what is older is not offered: "this car had a newer version of it already, and takes no older one". The same version again is. Where that word fails, all is offered.
- A version fits when it names this shell's interface (`plugins/INTERFACE`), this Qt and this machine, and needs nothing that the car lacks. Never an older one than is there.
- A person who can stand in for Nina (`kind: persona`, `persona-NAME`) is files alone: its version has no `interface` and no `qt`, and one package whose machine is `any`.
  A car that does not know them says of it "it is made for another version of the car's software". `release.py plugin --machine any` makes it; how a person is made: nina-car `core/carcore/personapack/PACKAGE.md`.
- A plugin's `view.title` comes as `title`, its name for a person; one without a view has none, and Settings shows `name`. Its `category` comes as it is: the words for it and their order are the page's (`plugins/settings/web/plugins.js`, `Kinds`), and a kind that it does not know is shown last under its own word.
- A plugin's small picture (`avatar: avatar.webp`, `protocol/README.md`) comes as `avatar`, its bytes in base64, so that it is shown before anything is installed; the depot has it with the
  plugin's other words, and `release.py` refuses a wrong one. `now` tells it as it is there, or not at all when it is no such picture. A car that doesn't know the field lets it be.
- And when this IVI Core reads every key of its `plugin.yaml` that is younger than the interface number: the version's `keys` (`system.address_families`, `system.units`), which the depot has from the manifest and IVI Core's `systemKeys()` holds. IVI Core refuses a manifest with a key that it doesn't know, and the interface number doesn't say which ones it knows. A car that doesn't know one is told "it needs a newer version of the car's software (KEY)" and is offered the newest version it can read. A version without keys is as old as the number. The package says the same to rpm (meta-ivx `ivx-plugin-interface.bbclass`: the System UI provides `ivx-plugin-key(KEY)`).
- Only while the car is parked (`theia-state --is PARKED`). No answer is no yes.
- `removable: false` in the plugin's own `plugin.yaml`: updated, never removed and never switched off.

`ivx-bundle plugin FILE NAME VERSION | remove NAME | mine | highest` does the work, with the rights on the vehicle, the trial run and the way back. When it
refuses, its last line is what the person reads.

## What is laid

A plugin's artifact, signed by the release key: type `ivx-plugin`, name `ivx-plugin-NAME-VERSION`; its payload is the .rpm files, and `bundle`: a line `plugin NAME VERSION`, and for each file
`package PACKAGE VERSION-RELEASE SHA256 FILE`.

What is kept, in `/var/lib/ivx/market`, which root alone writes: `depot.json`, `last.json` (what came of the last request, for a page that is shown anew: `now` tells it for two minutes), and while one
is at work `doing.json` and `get/`.

`market/release.py plugin` makes the artifact, unsigned, out of a plugin's packages, which say themselves what interface they were built with; the release key signs it after that.
Two runs make the same bytes: every member of what it writes has one time, `SOURCE_DATE_EPOCH` (a release's CI gives the tagged commit's) or 0, and root as its owner. A package whose file name mender-artifact would refuse (Yocto's `0.1+git0+…`) goes in under a name with `_` for each other character, and `bundle` names it so.
`market/whole.py`, by hand, runs all of it together: that tool, this program, the real `ivx-bundle`, rpm and mender-artifact in a played car, and the real depot service.

`python3 market/mutate.py` takes each rule away in turn; `//tests/market` must notice.

The image: CMake's `-DIVX_MARKET=ON` installs `/usr/libexec/ivx/ivx-plugind`, `/usr/share/ivx/INTERFACE`, `ivx-plugind.socket`,
`ivx-plugind@.service` and, for a look once a day, `ivx-plugind-look.timer` with `ivx-plugind-look@.service`. The socket and the timer are enabled. By hand, as root: `echo '{"do": "now"}' | socat - UNIX:/run/ivx-plugind.sock`.
