# market

`ivx-plugind`: what the System UI asks to install, update or remove a plugin of the car (IVX-HMI §19.1). It runs as root, and the shell does
not. systemd starts one for each connection (`Accept=yes`), so that none runs in between, and none is stopped when the shell starts anew with
the new plugin.

One line of JSON in, one out:

| Asked | Answer |
|---|---|
| `{"do": "now"}` | `{there, number, valid, plugins: [{name, category, about, removable, version, why}], doing, last}`; asks no network. `version` is the one that can be installed; empty: `why` says why none |
| `{"do": "refresh"}` | the listing is fetched again |
| `{"do": "install", "name": NAME}` | the newest version that fits, where the car has none or an older one |
| `{"do": "remove", "name": NAME}` | the plugin and what it kept |

All but `now` answer `{done, said}`; `said` is for the person. **A request has a plugin's name and nothing else**: no address, no version, no path.
Only root and the shell's user are answered (the socket's mode, and the peer's own uid).

## What decides

- `/etc/ivx/marketplace.json`: `{"server": "https://…"}`, and no other scheme; and `ca`, a file, where that server's certificate is not signed by a public one.
  Without it the car has no marketplace.
- **Whose a file is says `ivx-bundle`** (meta-ivx-emu, the update module): the listing and each package are Mender artifacts signed by the release key, checked by
  Mender's own tool against the keys of the car's security zone. No code here looks at a signature.
- The listing (schema 2) has a `number`, which never goes down, and `valid_until`, a year after it was signed. Past that
  day nothing is installed from it, and nothing removed. So a new one is signed before: `release.py listing --number N+1 --had marketplace.json`,
  signed and pushed. `market/ends.py` says how long there is; a daily workflow goes red and opens an issue from 30 days before.
  The day is that of the car's own clock. A board without a clock that runs on (the Pi) may be behind until it has the time, so an old listing is kept out only as well as that clock is right.
- A version fits when it names this shell's interface (`plugins/INTERFACE`), this Qt and this machine, and needs nothing that the car lacks. Never an older one than is there.
- Only while the car is parked (`theia-state --is PARKED`). No answer is no yes.
- `removable: false` in the plugin's own `plugin.yaml`: updated, never removed.
- A plugin that a person added and that the listing has no more is removed at the next look, without a word.

`ivx-bundle listing FILE | plugin FILE | remove NAME | mine` does the work, with the rights on the vehicle, the trial run and the way back. When it
refuses, its last line is what the person reads.

What it takes, each signed by the release key:

| | Type | Name | Payload |
|---|---|---|---|
| the listing | `ivx-marketplace` | `marketplace-20` and digits | `marketplace.json` |
| a plugin | `ivx-plugin` | `ivx-plugin-NAME-VERSION` | the .rpm files, and `bundle`: a line `plugin NAME VERSION`, and for each file `package PACKAGE VERSION-RELEASE SHA256 FILE` |

What is kept, in `/var/lib/ivx/market`, which root alone writes: `listing.json`, `last.json` (what came of the last request, for a page that is shown anew: `now` tells it for two minutes), and while one
is at work `doing.json` and `get/`.

`market/release.py` makes the artifacts and the listing, unsigned, out of a plugin's packages, which say themselves what interface they were built with; the release key signs each after it.
`python3 market/whole.py META_IVX_EMU`, by hand, runs all of it together: that tool, this program, the real `ivx-bundle`, rpm and mender-artifact, in a played car.

`python3 market/mutate.py` takes each rule away in turn; `//tests/market` must notice.

The image: CMake's `-DIVX_MARKET=ON` installs `/usr/libexec/ivx/ivx-plugind`, `/usr/share/ivx/INTERFACE`, `ivx-plugind.socket`,
`ivx-plugind@.service` and, for a look once a day, `ivx-plugind-look.timer` with `ivx-plugind-look@.service`. The socket and the timer are enabled. By hand, as root: `echo '{"do": "now"}' | socat - UNIX:/run/ivx-plugind.sock`.
