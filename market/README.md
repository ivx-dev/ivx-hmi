# market

`ivx-plugind`: what the System UI asks to install, update or remove a plugin of the car (IVX-HMI §19.1). It runs as root, and the shell does
not. systemd starts one for each connection (`Accept=yes`), so that none runs in between, and none is stopped when the shell starts anew with
the new plugin.

One line of JSON in, one out:

| Asked | Answer |
|---|---|
| `{"do": "now"}` | `{there, number, valid, plugins: [{name, category, about, removable, version, why, avatar, title}], doing, last}`; asks no network. `version` is the one that can be installed; empty: `why` says why none |
| `{"do": "refresh"}` | the listing is fetched again |
| `{"do": "install", "name": NAME}` | the newest version that fits, where the car has none or an older one |
| `{"do": "remove", "name": NAME}` | the plugin and what it kept |
| `{"do": "off" \| "on", "name": NAME}` | switched off, it stays installed and what it kept stays; also while the car drives |
| `{"do": "source", "server": URL}` | the development door (below): a second marketplace's address; `""` removes it |

All but `now` answer `{done, said}`; `said` is for the person. **A request has a plugin's name and nothing else**: no address, no version, no path.
The one exception is `source`, the development door, which carries an address and is built only with `-DIVX_MARKET_DEV_SOURCE=ON`.
Only root and the shell's user are answered (the socket's mode, and the peer's own uid).

## What decides

- `/etc/ivx/marketplace.json`: `{"server": "https://…"}`, and no other scheme; and `ca`, a file, where that server's certificate is not signed by a public one;
  and `hosts`, beside the listing's (below). Without it the car has no marketplace.
- **Whose a file is says `ivx-bundle`** (meta-ivx-emu, the update module): the listing and each package are Mender artifacts signed by the release key, checked by
  Mender's own tool against the keys of the car's security zone. No code here looks at a signature.
- The listing (schema 2 or 3, below) has a `number`, which never goes down, and `valid_until`, a year after it was signed. Past that
  day nothing is installed from it, and nothing removed. So a new one is signed before: `release.py listing --number N+1 --had marketplace.json`,
  signed and pushed. `market/ends.py` says how long there is; a daily workflow goes red and opens an issue from 30 days before.
  The day is that of the car's own clock. A board without a clock that runs on (the Pi) may be behind until it has the time, so an old listing is kept out only as well as that clock is right.
- A version fits when it names this shell's interface (`plugins/INTERFACE`), this Qt and this machine, and needs nothing that the car lacks. Never an older one than is there.
- A person who can stand in for Nina (`kind: persona`, `persona-NAME`) is files alone: its version in the listing has no `interface` and no `qt`, and one package whose machine is `any`.
  A car that does not know them says of it "it is made for another version of the car's software". `release.py plugin --machine any` makes it; how a person is made: nina-car `core/carcore/personapack/PACKAGE.md`.
- A plugin's `view.title` is in the listing as `title`, its name for a person; one without a view, and an entry of an older listing, has none, and Settings shows `name`.
- A plugin's small picture (`avatar: avatar.webp`, `protocol/README.md`) is in the listing as `avatar`, its bytes in base64, so that it is shown before anything is installed; `release.py` takes it from the
  newest package and refuses a wrong one. `now` tells it as it is there, or not at all when it is no such picture. A car that doesn't know the field lets it be.
- And when this IVI Core reads every key of its `plugin.yaml` that is younger than the interface number: the version's `keys` (`system.address_families`, `system.units`), which `release.py` takes from the manifest and IVI Core's `systemKeys()` holds. IVI Core refuses a manifest with a key that it doesn't know, and the interface number doesn't say which ones it knows. A car that doesn't know one is told "it needs a newer version of the car's software (KEY)" and is offered the newest version it can read. A version without keys is as old as the number. The package says the same to rpm (meta-ivx `ivx-plugin-interface.bbclass`: the System UI provides `ivx-plugin-key(KEY)`).
- Only while the car is parked (`theia-state --is PARKED`). No answer is no yes.
- `removable: false` in the plugin's own `plugin.yaml`: updated, never removed and never switched off.
- A plugin that a person added and that the listing has no more is removed at the next look, without a word.

`ivx-bundle listing FILE | plugin FILE | remove NAME | mine` does the work, with the rights on the vehicle, the trial run and the way back. When it
refuses, its last line is what the person reads.

## Schema 3: a package by its full address

The owner, 27 December 2026: a plugin's packages are released as GitHub Release assets of its own repository, and the marketplace
holds only the signed listing, which names each package by its full URL (ivx-docs `design/IVX-PLT/IVX_Plugin_Release_v0.1.md`).

Schema 2: `{schema: 2, number, valid_until, categories, plugins: [{name, category, description, removable, versions: [{version,
interface, qt, needs, services, keys (only when it has some), packages: [{machine, file, size, sha256}]}]}]}`; a package lies on the server beside the listing,
`server/` and its `file`. Schema 3 is the same, and a package may have `url` besides, its full `https://` address, where the car takes
it from; `file` stays, the name it has in the car. And at the top `hosts`: the hosts that a package's address may send the car on to.
The car reads both schemas; one that reads only schema 2 refuses a listing of 3, so a schema 2 listing is published until every car reads 3. A package's `url`
counts only in schema 3. The listing itself is still `server/marketplace.mender`, from `/etc/ivx/marketplace.json`, and follows no redirect.

**One redirect, to https://, to a host named.** A GitHub release asset's address always answers with a redirect to GitHub's object
store (`https://github.com/OWNER/REPO/releases/download/vX.Y.Z/FILE` to `objects.githubusercontent.com`). A package's fetch follows
one, only to `https://`, and only to a host of the signed listing's `hosts` or of `/etc/ivx/marketplace.json`'s, never of the program,
since GitHub's object host has changed before. Another scheme, a host not named, a second redirect, more bytes than the listing's `size`
or another SHA-256 than its `sha256` are refused, and nothing is laid. What is laid is still a Mender artifact that `ivx-bundle` checks
against the release key, as below: the address and the redirect change where it comes from, not whose it is.

## The development door: a second marketplace

DEVELOPMENT DOOR. A second marketplace typed in Settings is a tool for an attacker who reaches the screen or the shell's socket: it
points the car at a server of their choosing. It is safe only while every package must still be signed by the fleet's release key.
Remove the request, the stored file and the Settings path before any car goes to a person (owner, 27 Dec 2026).

It is there for fast test releases in the lab: a workstation serves a marketplace, and the car takes it beside its own. The
owner's words: "workaround for fast test release … this is like giving the hackers new tools, and in the final version we should remove this."

- One build switch: CMake `-DIVX_MARKET_DEV_SOURCE`, OFF unless asked for; the lab turns it on with Yocto's `PACKAGECONFIG[market-dev]`,
  and Bazel's builds have it ON for the tests (`//market:closed` is the OFF one). OFF, `source` is no request, no second marketplace is
  read, and `now` has no `source`. The same switch is in IVI Core's node (`ivi-core/node`, the forward of `Source`) and in the Settings
  plugin (`plugins/common/CarPluginsCard.h`). Removing it is that switch and the code under it: `main.cpp`, `Market.cpp`, `Market.h`,
  `ivi-core/node/CoreNode.cc`, `CarPluginsCard.h`, the door in `plugins/settings/web/data.js`, and `Source` in ivx's `manifests/ivi_core.art`.
- `{"do": "source", "server": URL}`: `https://`, or `http://` only to an address of a private network (10/8, 172.16/12, 192.168/16, fc00::/7) as a
  workstation in the lab has; `""` removes it. It is kept in `/var/lib/ivx/market/source.json`, which root alone writes, never in
  `/etc/ivx/marketplace.json`, which stays the car's own. Another address starts its listings' numbers anew.
- Its listing (`URL/marketplace.mender`) and its packages go through every check of the car's own: the module and the release key,
  the number that never goes down (its own), `valid_until`, the interface, Qt and machine, the size and the SHA-256. So it can offer
  only what the fleet's key signed. Its numbers are its own: it may offer an older listing that the key signed, until that listing's
  `valid_until`, though never an older version of a plugin than the car has.
- A refresh asks both, each though the other fails; the offers are merged, and of one plugin the higher version wins. What a person added
  goes at a refresh only when no listing has it, and only when every listing was taken.
- `now` tells it as `source: {server, number, valid}`, with `server` empty while there is none (so Settings knows the door is there);
  `valid` is that some listing the car has is valid. Settings, Plugins, Marketplace, Sources: Add with an `http(s)://` address sets it, and it
  stands there with Remove (`plugins/settings/web/plugins.js`).

## What is laid

What it takes, each signed by the release key:

| | Type | Name | Payload |
|---|---|---|---|
| the listing | `ivx-marketplace` | `marketplace-20` and digits | `marketplace.json` |
| a plugin | `ivx-plugin` | `ivx-plugin-NAME-VERSION` | the .rpm files, and `bundle`: a line `plugin NAME VERSION`, and for each file `package PACKAGE VERSION-RELEASE SHA256 FILE` |

What is kept, in `/var/lib/ivx/market`, which root alone writes: `listing.json`, `last.json` (what came of the last request, for a page that is shown anew: `now` tells it for two minutes), and while one
is at work `doing.json` and `get/`.

`market/release.py` makes the artifacts and the listing, unsigned, out of a plugin's packages, which say themselves what interface they were built with; the release key signs each after it.
Two runs make the same bytes: every member of what it writes has one time, `SOURCE_DATE_EPOCH` (a release's CI gives the tagged commit's) or 0, and root as its owner. A package whose file name mender-artifact would refuse (Yocto's `0.1+git0+…`) goes in under a name with `_` for each other character, and the list names it so.
`release.py listing --url-base URL` (or `--url FILE=URL`) and `--host HOST` write schema 3; without them it writes schema 2.
`python3 market/whole.py META_IVX_EMU`, by hand, runs all of it together: that tool, this program, the real `ivx-bundle`, rpm and mender-artifact, in a played car.

`python3 market/mutate.py` takes each rule away in turn; `//tests/market` must notice.

The image: CMake's `-DIVX_MARKET=ON` installs `/usr/libexec/ivx/ivx-plugind`, `/usr/share/ivx/INTERFACE`, `ivx-plugind.socket`,
`ivx-plugind@.service` and, for a look once a day, `ivx-plugind-look.timer` with `ivx-plugind-look@.service`. The socket and the timer are enabled. By hand, as root: `echo '{"do": "now"}' | socat - UNIX:/run/ivx-plugind.sock`.
