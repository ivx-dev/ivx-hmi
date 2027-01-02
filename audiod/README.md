# ivx-audiod: the audio service and its ports

The AUD policy core (`//audio`) on the live graph, in a process of its own. A
client that crashes or restarts, the System UI included, ends nothing but its own
leases. If the service itself ends, every lease ends with it, and a playing stream
stays muted until its client has registered and asked again.

| File | What |
|---|---|
| `AudioService` | the policy core and its backend on one event loop |
| `Port` | the socket: who a caller is, what it may ask, what it is told |
| `Wire` | the names and values on the socket |
| `heard/` | the model's files of the node that says which seat a turn was heard from; `heard/generate` makes them from ivx's `manifests/heard_from.art` |
| `NodePort`, `node/` | the port for plugins that are Theia nodes: its model, its node, and its way to the policy |
| `main.cpp` | `ivx-audiod [--socket PATH] [--plugins DIR] [--services DIR] [--heard-from-standin FILE] [--audio-capture [--capture-state FILE]] [--array FILE [--array-state FILE] [--array-directions]]`, on PipeWire |
| `CaptureService`, `wireplumber/` | who may hear the microphone; the session manager's hook and its check |
| `fixture.cpp` | `ivx-audiod-fixture`: the same port on the simulated backend, for tests |
| `client.cpp` | `ivx-audiod-client`: sends requests and prints what comes, for tests on a target |

## Who may ask

A caller is known by its process's name with its supervisor, which the service
looks up from the kernel's word on who connected. Nothing a client says counts.
The lookup is `ownerOfProcess` in `audio/Unit.h`, for callers and for the streams of
system parts alike; `callerOf` in `Port.cpp` reads the name. It is the systemd unit;
of a child of Theia's supervisor it is the user it runs as, `user:NAME` (IVX-PLT-SUP
§5b): the groups below the supervisor are its own user's and prove nothing. The user
is the kernel's word too: SO_PEERCRED of a caller, `pipewire.sec.uid` of a stream.
`root` and `theia` are nobody. In the platform's table such a part has `user: NAME`
in place of `unit:`.

| The process | is | may |
|---|---|---|
| `ivx-system-ui.service` | the System UI | read the whole state, move the master volume and mute, report the activity |
| `nina-car-core.service`, or the user `nina` | Nina herself, `"client": "Nina"` | ask for the system part whose role is `Assistant`; end what the media role plays, `{"op": "EndMedia"}` (her `sound_stop`): each holder is told `Revoked`, `Loss`, `UserIntent` and is not resumed; a call, guidance and her own voice are untouched; answered `{"reason": "None", "ended": N}` |
| `nina-plugin@NAME.service`, or the user `ivx-NAME` | the installed plugin NAME | ask for the system parts its `plugin.yaml` names |
| anything else | nobody | nothing: `Refused`, and the connection is closed |

The socket's file is open to everyone (mode 0666), on purpose. The clients run as
other users than the service, and the group a supervisor will give its children is
not settled; a file mode would only be a second, coarser list of who may ask. A
stranger is told `Refused` and closed before a byte of theirs is read as a request,
and holds no connection. What the mode does not stop is a local process that knocks
without end and costs the service time; that is to be closed with the group, once
the supervisor gives one.

A part whose plugin is a node needs no `socket`: it asks by the node port, and the part is known by its unit. Only a
plugin that is a node (it has an `id`) may ask for a part without one. The phone's entry:

    name: phone
    unit: wireplumber@bluetooth.service
    audio: {role: Call}

Its unit is the one that MAKES the call's sound: PipeWire's Bluetooth nodes live in WirePlumber's Bluetooth process, not in
the phone's plugin, and a part binds the streams of its unit alone (ivx-image's reading). The plugin still asks by its id.
That process plays hands-free alone (`bluez5.roles = [ hfp_hf ]`): a phone's music by Bluetooth would count as the call.

Whose sound a system part makes comes from `/etc/ivx/services.d`, and who may
speak for it from the installed manifests. Both are read at start. An entry that
does not fit (an unknown role, a unit named twice, a role the platform does not
give) is left out and named on stderr; the rest works. The roles there are `Music`
(the policy's `media`), `Navigation`, `Call`, `System` and `Assistant`: Nina's own voice, which only she
may ask for. A plugin that names a system part of that role is refused, here, by IVI Core
and by the installer. Her entry, `services.d/nina.yaml`, which needs no `socket`:

    name: nina
    unit: nina-car-core.service
    audio: {role: Assistant}

What a plugin's page plays (`ivi-core/web`) comes from the web engine's processes, which are the System UI's. Its
entry, `services.d/page.yaml`, needs no `socket` either:

    name: page
    unit: ivx-system-ui.service
    audio: {role: Music}

### A part with several roles

One process may make the sound of several roles: a projected phone plays music, its guidance, a call and its own
tones. Its entry names them all, `audio: {roles: [...]}`, and the plugin's `plugin.yaml` names the same ones:

    name: android-auto
    unit: ivx-android-auto-bridge.service
    socket: unix:///run/ivx-plugins/android-auto/bridge.sock
    audio: {roles: [Music, Navigation, Call, System]}

Each role is then a part of its own in the policy, `android-auto/Call` and so on, all of that unit. A stream of the
unit is that role's only if its `media.role` names it and the plugin has asked for that role; a stream that names
another role, or none, stays muted, and the service says so on stderr with the unit and the role it named, nothing
else of it (`aud.undeclared`). The binding stays by unit, which a plugin cannot forge; there is no token for a node
plugin. One client speaks for all the roles of a unit, each role once. `Assistant` is never one of several: Nina's voice
is a part of its own, and a plugin is refused it as before.

A request names the role: `role` on the socket (`RegisterStream`, `RequestFocus`, `ReportPlaybackIntent`), the field
`role` of `FocusRequest`, `FocusIntent` and `CallRouteAsk` on the node port. Without one it means the part's only role, as every ask
did before roles were named; of a part with several it is `UnknownStream`. A part's only role may be named too.

### The call and the system sounds

`Call` is two-way voice, a phone's call or its voice assistant. It ducks `Music` (to 0.15) and `Navigation` (to 0.4),
pauses Nina, and nothing ducks it: a prompt or a tone mixes in under it, Nina waits for it, a second call is refused.
A call asks `GAIN`, renewed while it lasts: `GAIN_TRANSIENT` would turn its ducks into pauses, as for every role. No
role here is a safety sound; when there is one, it is the only thing that may duck a call.

Where a call is heard is this service's (IVX-IMP-003, the call's sound). Only oFono's audio agent may connect a phone's
Bluetooth card, and in the image that agent is WirePlumber; the phone's plugin has no PipeWire of its own. So the plugin
asks here, by the node port's `Route` (`CallRouteAsk`: the part, its role, `ROUTE_CAR` or `ROUTE_HANDSET`), and this
service sets the card's profile through PipeWire: the hands-free profile (`audio-gateway`, PipeWire's name for it when
the phone is the gateway) for the car, `off` for the handset. WirePlumber then connects the SCO link or lets it go, and
the phone's own report says what came of it; the service does not wait for it. Only the process that holds a part of the
`Call` role, while that part's turn is granted, may ask; else `FOCUS_UNKNOWN_SERVICE` (not its part, not of that role)
or `FOCUS_NOT_COMPATIBLE` (its turn is not granted). No phone's card: `FOCUS_NO_CARD`; a card without that profile:
`FOCUS_AUDIO_FAILED`. The switch on a real card is checked in M6; the tests here use a stand-in card (`card` in the
fixture).

A ring ends an assistant's hearing (CON-T07). The phone's presenter tells what its link is in by the node port's `Phase`
(`CallPhaseAsk`: the part, its role, `CALL_NONE`, `CALL_RINGING` or `CALL_ACTIVE`, the id of its link, a revision). It
is taken only from who speaks for a part of the `Call` role, with no turn needed; from anybody else it is answered
`FOCUS_UNKNOWN_SERVICE` (`FOCUS_UNKNOWN_PLUGIN`), noted and counted. A revision not above the teller's last one is
late: `FOCUS_SUPERSEDED`, nothing changes. Of several tellers the strongest counts: a call before a ring before none.
What a teller said ends with it, as its leases do (its address gone, another start of it, it cannot be told). The
phase is in the System UI's snapshot as `callPhase` (`None`, `Ringing`, `Active`), and with `--audio-capture` it goes to
`audio/Capture`: at the first ring every assistant's route ends (`TakenByCall`); what the call's end gives back is under
"Who may hear the microphone". Without the switch the ask is answered all the same and only the snapshot says it.

A call's mute is this service's too, on the car's side. oFono 2.19's hands-free driver has no mute
(`drivers/hfpmodem/call-volume.c`: `.mute = NULL`), so `CallVolume.Muted` answers NotImplemented for every phone; the
car mutes what goes to the phone instead.

A call's microphone is born muted. The session manager's hook (ivx-image's WirePlumber) mutes the echo canceller's
source `ivx.call.source`, a phone's `bluez_output.*` and any recording stream of media.role `Call` (as Android Auto's
microphone) when they appear, and then marks each: metadata `ivx-aud`, subject the node's id, key `muted`, value its
`object.serial`, as for playback streams. This service touches only marked call nodes, by their own Props mute, never a
link; a call node that stays unmarked is left alone and said once. The mark may come before the registry shows the node
or after; WirePlumber restarted, its new hook mutes and marks again what is there, and the state is written again.
Every marked node gets the same state:

- no `Call` turn granted: muted (the service never unmutes them then);
- a `Call` turn granted: heard, unless its holder said `Mute` on, or a mute kept over a restart holds (below).

The state is applied at once: at the start (muted), after reconnecting to PipeWire (tried again from 50 ms, doubling to
500 ms), on every newly marked node, and on every change of the turns. The node port's `Mute` (`CallMuteAsk`: the part,
its role, `on`) is asked under the same rule as `Route`: only the process that holds a part of the `Call` role, while its
turn is granted; asked again in the state it is in, it is done again. The holder's mute lasts while its turn stands
(granted, or suspended for a while): given back, run out or its process gone, it ends, so the next turn is heard. Every
answer to that plugin says `muted` (the service's word, `FocusAnswer.muted`). No audio graph: `FOCUS_AUDIO_FAILED`.

A holder's mute outlives the service's own restart (fail closed: if the service dies during a muted call, the driver is
never heard who believes they are muted). While a holder's mute is on, a marker `call-muted` is in the port's folder
(`--call-state`, `/run/ivx` by default: the unit's RuntimeDirectory, which the image keeps over a restart with
RuntimeDirectoryPreserve=restart; the old `audio.sock` there stays too, and is replaced when the port listens). It is
written and on the disk (fsync) before any answer says `muted`, and removed when the mute ends. At the start, a marker
(an empty or a broken one too, or one that cannot be looked at) keeps the call muted, also once a `Call` turn is granted,
until (a) the holder of a `Call` part takes its turn again and says its state (`Mute` on: a mute as any other; off:
heard) or gives that turn back, or (b) no `Call` turn is granted within 10 s of the start, or (c) the graph, once known,
has no call's microphone left. Then the marker goes and the state above applies. While it waits, the answers to that
holder say `muted`.

The bookkeeping is `audio/CallMute.h` and `audio/Backoff.h` (`call_mute_test`); the graph's side is PW-15 (a test hook
marks the nodes) and PW-09 (the reconnects) against a private daemon; the fixture prints `callmute on|off` when the state
changes.

This service writes no links. The echo canceller's place is the image's WirePlumber configuration (meta-ivx, ivx-image):
streams of the role `Call` and the hands-free nodes (by name) go through PipeWire's `webrtc-echo-cancel`. Not
`Communication`: Nina's recorder is named so, and her microphone is no call. Here the call has its
turn and its ducks.

`System` is a source's short sounds, a phone's own tones: mixed in, it ducks nothing and nothing ducks it.

A plugin that names `page` in its `plugin.yaml` asks for the turn like any other. All pages are this one part: two of
them cannot be told apart, so the second plugin is told `InUse`. And one sound of it is let through at a time.

## The port, version 1

`/run/ivx/audio.sock`, `SOCK_SEQPACKET`, one JSON object per packet: at most 4 KB
to the service, 64 KB from it. The first packet is the service's:

    {"event": "Hello", "version": 1, "epoch": "4151182346071785", "client": "web-radio"}

A request has an `id` of the client's choice and an `op`. Its answer has the same
`id` and a `reason`, `"None"` when accepted, and comes before any event the
request causes.

| `op` | Fields | Answer |
|---|---|---|
| `RegisterStream` | `stream`: the system part, `mpd` | `role` |
| `RequestFocus` | `stream`, `mode`: `GAIN`, `GAIN_TRANSIENT`, `GAIN_TRANSIENT_MAY_DUCK`; `durationMs`, at most 15000, for the transient ones | `lease`, `state`: `Pending`, `Delayed` or `Denied`, never `Active` |
| `RenewFocus` | `lease` | only a `GAIN` lease can be renewed; it lives 30 s |
| `ReleaseFocus` | `lease` | accepted also when already released |
| `ReportPlaybackIntent` | `stream`, `intent`: `Playing`, `Paused`, `Stopped`, `SourceChanged` | |
| `GetSnapshot` | | the client's own `streams` and `leases`, `revision` |

    {"event": "FocusStateChanged", "revision": 41, "lease": 7, "stream": "mpd", "state": "Suspended",
     "notice": "LossTransient", "reason": "None", "resume": false}

| `state`, `notice` | The client |
|---|---|
| `Active`, `Granted` | may play |
| `Active`, `LossTransientCanDuck` | is quieter; does nothing |
| `Suspended`, `LossTransient` | pauses within 1 s, else it is muted |
| `Active`, `Restored` | has its level back, after a duck or a pause; plays again if it paused and `resume` is true |
| `Revoked`, `Loss` | stops; `Preempted` is another source, `Expired` a lease not renewed |

The intent is what the person wants, not what the service did: a client that pauses
because it was `Suspended` does not report `Paused`. If it does, it says that the
person paused, and `Restored` comes with `resume` false.

`Pending` and `Delayed` are told as events too, with the notice `None`. A
registration is refused with `UnknownStream` (not in the caller's manifest, or not
in the table) or `InUse` (another plugin has it).

The connection is the client. When it closes, its streams and leases are gone. A
client has one: a newer one takes over from the older. A client that sends a
packet that is no JSON object, or too large a one, or that does not read, is
disconnected.

Only for the System UI: `GetSnapshot` answers with the whole state (`snapshot`,
`backend`, `error`) and `AudioStateChanged` brings it after each change;
`AudioControlIntent` has the `binding` and one of `gain`, `steps`, `mute`;
`ActivityContextChanged` has `activity`, `presentation`, `revision`. The whole state also has `callPhase` (the node
port's `Phase`, below).

## The ReSpeaker array's values (`--array`, `/etc/ivx/target.d/respeaker.env`; `--array-state`, `/run/ivx/respeaker.json`)

The array (USB 2886:0018) forgets its processing parameters at every power-up and replug, and its defaults have its
automatic gain on: with it its echo canceller takes away nothing of Nina's voice, and her dialogue hears her own words
as the person's (pi4-nuc-5, 30 December 2026: 0 dB removed with it, 26-27 dB without; her voice paused 3.2 s three
times in one reply). Where the board's file is there, ivx-audiod looks at the array every 2 s, on a thread of its own
(a control transfer takes about 16 ms on pi4-nuc-5; each waits at most 100 ms, and the first that gets no answer ends
the look), so that its clients are never kept waiting:

- not set at its place on the bus (at the start, after a replug): it writes the file's values and reads them back;
- set: it reads them back at every look (two control transfers), for a USB reset or the firmware's own restart keeps
  the array's place on the bus. One look that differs and they do not hold, at once; they are set again;
- they hold only after two good looks in a row (the set's read-back the first);
- values that cannot be set are tried again after 2 s, 4 s, ... up to a minute;
- a line of the board's file that is not taken (a name not in the table, a value out of range): the others are set,
  but the values are never said to hold, and one Error names the line. A refused `AGCONOFF=2` must not leave the
  array's own gain on under the board's levels.

Lines: the set with its read-back, and the values holding (Info); a failure or a loss (Error, naming the values and
what it means for Nina), at once after a quiet minute and else not, so a run of failures is not a line every 2 s; the
array gone (Info). No array: nothing more is said.

Her core takes the board's levels (its floor and barge-in margin, set for the array's values) only while the state
file says `held`: `{"array":"held"|"not held","at":"/dev/bus/usb/BBB/DDD","values":{… as read back}}`, or
`{"array":"gone"}`. It is written whole (renamed over), 0644, by ivx-audiod alone, and only when it changes;
`{"array":"not held"}` first, before the first look, so that an earlier ivx-audiod's `held` is never believed. A state
that cannot be written: the file there is removed (a stale `held` is worse than none), with one Error line. No board's
file: the state file is removed, and she keeps the shipped levels.

The file is the board's configuration package's, and so is the right to the device: its udev rule, which runs
nothing and gives write access to the array (USB 2886:0018) to ivx-audiod's user alone, not to a group that other
services hold (the security model's list of rights). `audio/Respeaker.h` has the parameters and their encoding, the
maker's.

### Where it hears a voice (`--array-directions`, off in every image)

With the switch the same thread also asks the array, four times a second at most, whether it hears a voice
(`VOICEACTIVITY`, 19/32), and only then from where (`DOAANGLE`, 21/0: whole degrees, 0 to 359; the maker says "orientation
depends on build configuration", and not how often it is renewed). One transfer of about 16 ms, or two. The readings are
in this process's memory for 30 s and go out in one way: in the answer to her core's `HeardFrom` (below), those within
the turn, 32 at most. No log line, no file and no trace has one: the node is no reporting one (`reporting = false`), so
Theia's tracer has nothing of its messages. The array gone, or not answering: none, until its next good look.

This service does not judge them and knows no seat from them: whether a turn's readings agree, and which directions are
the wheel's place, is her core's (nina-car, `cabin.wheel_sector`).

## Who may hear the microphone (`--audio-capture`, off in every image)

With the switch the service decides who hears (IVX-AUD §9, `audio/Capture.h`); without it these operations are not known
(`InvalidValue`), and the session manager links a recorder as ever.

| `op` | Who | Fields | Answer |
|---|---|---|---|
| `RequestCapture` | who speaks for a part of the role `Assistant`, and has registered it | `stream`: `nina`; `purpose`: `Wake` or `Speech` | `route`, `state`: `Opening`, never `Granted`; or a refusal |
| `ReleaseCapture` | the same | `route` | |
| `MicrophoneMute` | the System UI | `mute` | |
| `AssistantActivated` | the System UI: the person has turned to her, by a tap or her key | `stream` | `None`: she may ask again; else why not |

    {"event": "CaptureStateChanged", "revision": 3, "stream": "nina", "route": 2, "state": "Granted"}
    {"event": "CaptureStateChanged", "revision": 4, "stream": "nina", "route": 2, "state": "Ended", "reason": "TakenByMute"}
    {"event": "AssistantActivated", "stream": "nina"}
    {"event": "CallOver", "stream": "nina"}

The System UI says `AssistantActivated` when her orb is tapped and when the keyboard's voice key is switched on, and only to a
service that decides about the microphone. `MicrophoneMute` it can send (`AudioHost::muteMicrophone`); no screen has the switch yet.
A tap on her face in her own window, and her microphone switched on there, come the same way: `ask hear` of `ivx.persona/1`, passed on.

The reasons are `Refusal` in `audio/Capture.h`, by name. The System UI's `GetSnapshot` and `AudioStateChanged` have `capture`:
`device`, `muted`, `hearing` (who hears now, also one that is not cut off yet), `activated`, `stuck`.

Nina hears for her name from the start. **After a call** (ended, missed or declined; IVX-EXP 10.1) she has the microphone
back and is asleep until her name: `CallOver` tells her, and she may ask for `Wake` again; `Speech` still wants a fresh
turning to her, which her name or a tap is. It needs the phone's presenter to have said that the call is over: a teller
that is only gone, and a service that was restarted in the middle of a call, know nothing of that, and she is refused
`NotActivated` until turned to. **After a mute or the loss of the device** she is refused `NotActivated` until the System
UI says that the person turned to her, whatever calls came meanwhile. Her restart changes nothing of any of this, nor
does the service's: it keeps them in `--capture-state` (`/var/lib/ivx/audio-capture.json`). A file that cannot be read
says that nobody may hear yet.

On the graph it takes the session manager's hook, `wireplumber/` (two files; meta-ivx's package `ivx-audio-capture`
lays them and starts this service and Nina's core with their switches, together or not at all): a recorder that has no route is
not linked to a microphone, without an error to it, and is linked once it has one. The service takes away what is linked past
that. Each knows of the other: no hook, and nothing is granted (`NotReady`); no service, and the hook holds everybody.
Who records what the car plays is left alone. `wireplumber/check.py` runs all of it on an image's own PipeWire and
WirePlumber in a sandbox, by hand: CI has no image.

Not closed: while the service is dead, a program that links the microphone to itself is not stopped, for the hook decides only about
the session manager's own links; and a program that opens the sound device past PipeWire is outside of all this.

## The port for plugins that are nodes

A plugin whose lower part is a Theia node (IVX-HMI §19.2) asks by typed messages:
`node/model/package.art`, served at `0xd0495303`, instance 0 (ivx
`manifests/addresses.yaml`). It is beside the socket and before the same policy: what
the two tables above say of modes, states and notices holds here too.

- **Who asks.** A request names the plugin's id, which is the `id` in its `plugin.yaml`
  and the instance of its node's address. That is a claim, not a proof (accepted in
  §19.2). `start` names the process: another start is a new process, and what the one
  before it held ends.
- **`Request`** registers the service and asks for the turn in one. The answer is
  pending, delayed or denied. The grant is a decision, and it may arrive before the
  answer does.
- **Decisions** go to the plugin's own address, one connection for each plugin, in
  order. The revision tells: a lower one is old, and the last one may come twice after
  a restart.
- **When its leases end:** its address leaves TIPC's name table; another start asks;
  or it cannot be told, because it has no address or takes no message for a second. A `GAIN` lease not renewed ends after 30 s as everywhere.
- **`FOCUS_NO_ANSWER`:** the service was busy for 400 ms. Nothing was done, and nothing
  will be.
- **The intent is the person's wish.** Report `PLAYING` when the person asks, not when a
  sound is heard: a call may pause the plugin in between, and `resume` follows the
  intent.

If the address is taken or the kernel has no TIPC, the service says so on stderr and
goes on with the socket. An image built with the target's SDK has the socket only,
until Theia's runtime is in that SDK.

## Which seat a turn was heard from

Nina's core asks `HeardFrom` at `0xd0495308`, instance 0, when a turn has ended: its begin and end in ms of
CLOCK_MONOTONIC. She waits 100 ms at most, and no answer is `HEARD_NOT_DETERMINED`. The seat gives the turn its role: the
driver is the owner, the front passenger a member, the rear and what is not determined a guest (IVX-AI section 10). It is
a node of its own, so a plugin's question that waits for a busy service does not hold hers up, and the log has nothing of it.

No microphone here knows a seat: without a stand-in it is always not determined, and everybody a guest. The ReSpeaker
array knows directions: with `--array-directions` the answer has its readings within the turn (`readings`: how long before
the turn's end, and the degrees), and her core makes of them what it can. In
the emulator `--heard-from-standin FILE` names a file, by agreement `/etc/ivx/heard-from`, that is read again at each
question: one word, `driver`, `passenger`, `rear` or `unknown`. No file is the driver, any other word is unknown, and
each answer says that it is a stand-in's. Directions after the word (`unknown 320`, or several: `unknown 320 40`) are a
fixture for the readings: one every 250 ms of the turn, each in its turn. It is no array, and no car has it.

## Tests

    scripts/bazel test --lockfile_mode=error //tests/audiod/...
    python3 audiod/mutate.py      # by hand: each rule reverted must fail its test

`audio_port_test` speaks the port packet by packet with the fixture, and checks
that `ivx-audiod` itself refuses a caller that only claims a name.
`audio_node_test` does the same for the plugins' nodes, with processes that are killed,
frozen and restarted; it needs the kernel's TIPC and has a network namespace of its own.
`audio_service_ui_test` runs the System UI on it, with either of the two restarted.

The fixture runs outside a supervisor, so there a client says who it is, in its
first packet: `{"op": "Hello", "client": "web-radio"}`. That code is in
`fixture.cpp` alone, which is not packaged and does not serve `/run/ivx`. Its
commands on stdin (a sound appears, a prompt, a call, another source) are listed at
the top of the file.
