# The web radio

Two parts, on their way to one plugin of IVX's own (IVX-HMI §19.2). The view still
draws Nina's module; `radio/` is what will replace the module in the car.

## `radio/`: what the radio does

Plain C++: no Theia, no Qt. The plugin's node will call it.

| File | What |
|---|---|
| `Radio` | the state machine: play, next, stop, the time, the player's and the audio service's word. Nothing in it waits |
| `Mpd` | the player: mpd on its Unix socket, one connection on a thread of its own |
| `Stations` | the five stations, and which one a person means |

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

    scripts/bazel test --lockfile_mode=error //plugins/web-radio:all
    python3 plugins/web-radio/radio/mutate.py     # by hand: each rule taken out must fail a test

## The view

`libweb-radio-view.so`, loaded by IVI Core for the installed plugin `web-radio`
(IVX-HMI §19, `ivi-core/README.md`). The module that decides everything is
Nina's `nina-radio-plugin`; the sound is mpd's, under a focus that the plugin's
host asks from `ivx-audiod`. This part draws the module's state and sends its calls.

| File | What |
|---|---|
| `Radio.qml` | the state in words, and the calls: shared by both presentations |
| `Card.qml` | Home: what plays, play or stop, next |
| `Panel.qml` | full: the same, and the stations |
| `Status`, `Controls`, `Control`, `Symbol`, `Look` | their parts; the signs are drawn, no font has to have them |

Routes: `/ui/stations`, `/ui/play {station}`, `/ui/next`, `/ui/stop`; the state
comes with `/ui/state` and `/ui/events`, which are Core's.

| The module's `state` | The person reads |
|---|---|
| `stopped` | Stopped; with a `warning`, the warning |
| `waiting` | Waiting for another sound to end… |
| `starting` | Starting… |
| `playing` | Playing |
| `paused` | Paused by the car. It goes on by itself. |
| any other | the station, and no claim |
| its host is away | the last state, and that it may be old |

`waiting` and `paused` are asked of the module, not in it yet.

A press is pending until the state it led to has come as an event. A refusal
brings no event: it is shown from the answer for four seconds. While nothing plays, the title is the
station that play will start: the last one seen by this view, else the first that
gave sound. Names and warnings come from outside and are drawn as plain text.

    scripts/bazel test --lockfile_mode=error //tests/web-radio/...
    python3 plugins/web-radio/mutate.py      # by hand: each rule reverted must fail it
