# The web radio's view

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
