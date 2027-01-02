# The web radio

A plugin of IVX's own (IVX-HMI §19.2, `plugins/common/README.md`), id 1. Its process decides everything; the sound is
mpd's, on a turn that the process asks of `ivx-audiod`; its view draws the state and sends the person's calls.

| Folder | What |
|---|---|
| `radio/` | what the radio does: plain C++, no Theia, no Qt |
| `system/web_radio/` | the model: eight operations (`Now`, `List`, `Play`, `Next`, `Stop`, `Like`, `Find`, `Found`) and one event, `RadioState` |
| `apps/WebRadioPlugin/` | the process: messages in, messages out |
| `apps/WebRadioView/` | the library that IVI Core loads |
| `qml/` | what the person sees: the small card, native |
| `web/` | the card opened: Nina Live's Radio card as a page (`web/page.js`, `web/NOTICE`): its stations, find by name, favourites and the ones played lately (the radio's) |
| `nina/` | what Nina reads: her tools, the rules her Director loads, and what she must know of the radio |

Only `impl/` in `apps/` is written by hand; the rest is `plugins/generate plugins/web_radio`.

## When the car's sound starts anew

What plays comes back by itself (AUD-T24 to T26). The audio service goes while the turn is the radio's: the radio stops its player,
waits, and asks whoever comes next once a second, for 30 s at most. A station that played and ends is begun once more after 3 s, its
turn kept, and not a second time within a minute. It does not come back when the car had paused it or it had no turn yet: the next
service does not know of a call from before.

## What is installed

| What | Where | Built on the host by |
|---|---|---|
| the folder: `plugin.yaml`, `view/<machine>/libWebRadioView.so`, `nina/` | `/usr/share/ivx/plugins/web-radio/` | `@web_radio//:web-radio.tar` |
| the process | `/usr/libexec/ivx/web-radio/web_radio` | `@web_radio//apps/WebRadioPlugin/main:web_radio` |
| its parameters | `/usr/libexec/ivx/web-radio/web_radio.json` | `config/web_radio.json` |

For the image `cmake --install` puts all of it there (`-DIVX_THEIA=ON`, `plugins/plugin.cmake`).

The process is a child of Theia's supervisor, by a file of this package beside Theia's own tree:
`/usr/lib/theia/tree.d/ivx-web-radio.json`, made from `plugin.yaml` (`plugins/tree.cmake`; Theia 0.3.3 or later).

Its `nodes` are for Theia's trace tools (`tdb`, `rtdb`): without it they do not find the radio.

It starts in any order with mpd, `ivx-audiod`, the System UI and Nina, and each of them may leave and come back.
Its folder and its process are one build's: the process says the SHA-256 of its messages and their bounds when it attaches, and Nina does
not take one whose `nina/messages.binpb` or `nina/bounds.options` is another.

## `radio/`

| File | What |
|---|---|
| `Radio` | the state machine: play, next, stop, the time, the player's and the audio service's word. Nothing in it waits |
| `Mpd` | the player: mpd on its Unix socket, one connection on a thread of its own |
| `Stations` | the five stations, and which one a person means |
| `Directory` | what is asked of Radio Browser, and what of its answer is taken |

It behaves as Nina Live's module does (`nina-radio-plugin` 3c3c870), but for six
faults of the module that are not copied:

| | The module | Here |
|---|---|---|
| F1 | `play` or `next` while the car has paused it starts the player | the new station is taken, and starts when the car lets it |
| F2 | after a restart the player goes on with nobody in charge of it | the first thing said is stop |
| F3 | a turn denied or not answered leaves the player on | whenever the radio is stopped, the player was told so |
| F4 | after a failure it still says that it is to play, and an old warning survives a stop | both end |
| F5 | a station that is heard again stays set aside | it is not any more |
| F6 | after `next`, or a stop and a new play: paused by the car before the station is heard, it never goes on | the wish to play is told at the start, not at the first sound |

## The process

| | Value | Why |
|---|---|---|
| `handler_limit_ms` | 3000 | a handler asks the audio service three times at most: 300 + 3 x 500 ms. It never waits for mpd |
| memory (`mem_limit_bytes`, in the supervisor's manifest) | 1 GiB | it is address space that Theia limits: 9 threads reserve 464 MB, of which 4 MB are used |

`IVX_MPD_SOCKET` names mpd's socket for tests; without it, `/run/mpd/socket`.

**After a crash it plays again by itself what it played; at the car's start it is quiet** (the owner's ruling). The station
that is wanted is `Kept` (`plugins/common`) in the folder `run` that `plugin.yaml` asks for.

**What is liked, and which stations were heard last,** stay for good, in the folder `state`: `RadioState.liked` and `lately`, by id. A like
that could not be written down is refused (`RADIO_NOT_KEPT`). `Like` is for the view; Nina has no tool for it.

**Finding a station by its name** (`Find`, for the view) looks through the radio's own stations and asks Radio Browser, a public directory
of stations: it is told that name, `ivx-radio/0.1` and, as any server, the car's internet address; nobody is asked before a person
looks for one. Anybody can write into that directory, so a station whose address is inside a car or a home is not taken
(`outside()`; a *name* that leads there is not seen). Nor is one the player has no decoder for: it is asked for its list
(`decoders`) at each connection, so an image whose mpd has AAC finds AAC stations too. Playlists of pieces (HLS) are left out. A found station that is played or liked is one of the radio's from then on, after its
own five: 16 at most, and one that is not liked and was not heard for longest goes for a new one. `IVX_RADIO_DIRECTORY` names another
directory, for tests.

**A station played by a name** that is none of the radio's (`Play`, Nina's way) is looked for in the same directory, apart
from the view's search, and the first one found is played. Meanwhile it is starting, with the words for a name, and what
sounded goes on. Nothing found, or no answer within 8 s: what played before plays on (or the radio stays stopped), and
the state has the problem and the words. Stop, next, another play and the view's own `Find` end it.

| Then | The next process |
|---|---|
| it died, was killed or replaced because it hung, while it played, waited or was paused by the car | plays that station, on a turn it asks for anew |
| stopped by the person, by another source, or because the station gave no sound | is quiet |
| ended in order (the supervisor stopped it) | is quiet |
| died again before the sound was back | is quiet: what kills it is not tried for ever |

If it cannot write there, it says so in its log and plays on.

Dying at each start is the supervisor's to end, as for every plugin.

## The view

| File | What |
|---|---|
| `Radio.qml` | the state in words, and the calls: shared by both presentations |
| `Card.qml` | Home: what plays, play or stop, next |
| `Panel.qml` | full, as it was before `web/`: only `tests/web-radio` still shows it |
| `Controls.qml` | their buttons |

All of it is made of the elements of [`ivi-core/catalog`](../../ivi-core/catalog/README.md); the head with the line
of the state is IVI Core's.

| `state` | The person reads |
|---|---|
| `stopped` | Stopped; with a `problem`, what it was |
| `waiting` | by `waits`, which is what the audio service told: `otherSound` Waiting for another sound; `carsSound` Waiting for the car's sound; else as `starting`, no cause said |
| `starting` | Starting… |
| `playing` | Playing |
| `paused` | Paused by the car. It goes on by itself. |
| any other | the station, and no claim |
| nobody there | the last state, and that it may be old |

The process says a problem as a number; the words are the view's. A press is pending until its answer. A refusal is
shown for four seconds, or until the next state. While nothing plays, the title is the station that play will start:
the last one seen by this view, else the first that gave sound. Names come from outside and are drawn as plain text.

## Tests

```sh
scripts/bazel test --lockfile_mode=error @web_radio//radio:all       # what it does, and mpd
scripts/bazel test --lockfile_mode=error //tests/web-radio/...       # the view in the System UI
scripts/bazel test --lockfile_mode=error //tests/node-plugin/...     # all its processes, killed and frozen
scripts/with-nina web_radio                                          # the same with the real Nina, whom it builds
```

By hand, each rule taken out must fail a test: `radio/mutate.py`, `qml/mutate.py`, `tests/node-plugin/mutate.py`.
`tests/node-plugin/tdb_check.py` reads its calls and events with Theia's `tdb`.
