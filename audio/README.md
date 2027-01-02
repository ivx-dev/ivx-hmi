# audio: IVX Audio Manager (AUD) policy core

The playback-focus policy of IVX-AUD v0.1 (§5 to §8) for one cabin zone, as plain
C++ with no Qt and no PipeWire, plus a simulated backend. This is step 2 of
work item ivx-aud-focus. The System UI's audio control (step 3) and the PipeWire
backend (step 4) come later.

| File | What |
|---|---|
| `Audio.h` | The contract values: modes, lease states, notices, reasons, the snapshot, and `Config` with the reference policy and its validation |
| `Backend.h` | The backend adapter: four properties, commands, confirmations, outside changes, stream events, restart with snapshot |
| `Policy.h/.cpp` | The policy core (`ivx::audio::Policy`) |
| `Random.h` | The product's token source (the OS random generator) |
| `Simulated.h/.cpp` | The simulated backend, driven by tests |
| `policy_test.cpp` | `//audio:policy_test` |
| `Respeaker.h/.cpp` | The ReSpeaker array's (USB 2886:0018) parameters: the board's values (`/etc/ivx/target.d/respeaker.env`), set by ivx-audiod each time the array appears and read back; and, with `--array-directions`, from where it hears a voice (`Directions`: some seconds, in memory only, in no log), `//audio:respeaker_test` |
| `GraphCheck.h` | `aud-graph-check`'s tone meter and role-loopback verdict, tested by `//audio:graph_check_test` |
| `mutate.py` | The mutation check, run by hand: each rule reverted must fail the test |

```sh
scripts/bazel test --lockfile_mode=error //audio/...
python3 audio/mutate.py   # by hand; about a minute
```

## What the core guarantees

- **Roles:** a role comes from trusted registration (application to role in
  `Config`), never from the caller.
- **Grants:** a request gets Pending, Delayed or Denied in its reply, never
  Active. The lease becomes Active, with a GAIN notice, in this order:
  1. Every stream it ducks is confirmed at its new gain, or is silent (not
     running, or muted), and every stream it pauses is silent. The duck of a
     silent stream is sent as well, before the unmute of step 2.
  2. Only then is its own stream unmuted. It stays muted until this point, so a
     client that plays before its GAIN is not heard over an unducked source.
  3. Once that unmute is confirmed, the lease is Active.
- **Volume steps:** `stepUserVolume` moves the master by `Config::volumeStep`
  from the value AUD is taking it to, not from the last confirmed one, so quick
  steps (a dial) all count. The control still shows the confirmed value.
- **Gain (§7):**
  - Stream gain = role trim × the strongest duck (the minimum) over admitted
    leases.
  - Effective gain = master × stream gain.
  - The master is the user's base gain, shown as confirmed and never as the
    ducked value.
- **Suspension:** a newer admitted lease suspends the older leases it pauses.
  - GAIN_TRANSIENT turns a duck into a pause.
  - A new request into a role that an admitted lease is pausing is delayed, not
    started underneath it.
  - Ordering by admission makes this deterministic and free of cycles.
- **Two bounds, both from `Config`:**
  - A command that is not confirmed within `confirmTimeout` (500 ms) fails.
  - A pending lease is revoked when it is not Active within two
    `confirmTimeout`s (what it ducks or silences, then its own stream), plus
    `pauseTimeout` (1000 ms) when it suspends someone.
  - A suspended client that has not paused by `pauseTimeout` is muted in the
    graph, so the winner never waits longer than that.
- **Release:** release is idempotent. A cross-client release, a stale epoch and
  a stale token are refused. The delayed queue is bounded (`queueLimit`) and a
  delayed request expires (`delayValidity`).
- **Owner death:** the client's leases are revoked. Its streams are unbound and
  then muted as unbound.
- **Unbound streams** are audible in PipeWire unless AUD acts. The backend
  reports them, AUD mutes them by node serial when `unbound = Mute` (the
  default), and the snapshot lists them.
- **Tokens:** 128 bits from an injected `Entropy`, like the clock: `Random.h` in
  the product, a fixed sequence in tests. A token cannot be derived from the
  epoch and a count of streams.
- **Control binding (§19.2):** a control intent carries the binding's identity
  and revision. AUD admits it only under the binding trusted policy last
  installed. `installBinding` refuses an older revision. At start the binding is
  `Config::localControl`, the preapproved `systemui.master`, so the master
  control works before L8 has installed anything (AUD-EXP-P06).
- **Stream binding:** a stream node binds to a registration when both the token
  (`ivx.aud.stream`) and the pid match. With no token, it binds only when the
  pid has exactly one unbound registration.
  - A token is not authentication. Every application runs as `agl-driver`, so
    pid and application name identify a client only as far as the launcher that
    started it vouches for them.
- **Second writer (§8):** an outside change to a property AUD owns is published
  and re-applied once.
  - A second change to the same property within `fightWindow` (2000 ms) means
    two writers are fighting. That property is degraded and AUD stops writing it,
    so there is no write loop. A request that needs it is not granted and ends at
    its bound (reason: backend degraded). Everything else keeps working.
  - Changes further apart are separate incidents, each re-applied once.
  - After `retryQuiet` (30000 ms) with no outside change, AUD writes the property
    once more. If that holds, it is no longer degraded. A change right after
    that write counts as a fight again. A backend restart also clears it.
- **Backend restart (new epoch):**
  - The backend's snapshot replaces everything AUD knew about the graph.
  - Every lease is suspended until the snapshot is reconciled. Their ducks hold
    meanwhile, so media does not jump to full level.
  - Confirmations and events from the old epoch are dropped.
  - A command that fails or times out during reconciliation counts as settled,
    so a lost command cannot hold every lease suspended.
- **User intent** is tracked apart from suspension.
  - A source change or stop during an interruption ends the lease (LOSS).
  - After a manual pause, the restore notice carries `resume = false`.
- **L8 activity context** is recorded for correlation only and never acted on.

## Who may hear the microphone

`Capture` (IVX-AUD §9) is the policy: a route is given for a purpose, to a registered program that the person has turned to,
and counts when it is open; a ring, the person's switch or an unplugged device takes it, and nothing gives it back by itself; a
call hears only when the others are known to have stopped. `state()` says who really hears. One that hears for its name (Nina,
`standing`) needs nobody to turn to it at a start; after a ring or a mute it does, also when it or the service restarts meanwhile.

`CaptureGraph` is its microphone on a live graph: together with the session manager's hook it links a recording stream only
while its owner has a route, and takes away a link that nobody granted. **`ivx-audiod --audio-capture`, off in every image**
(`audiod/README.md`). No telephone is behind any of it yet.

## In the System UI

`audiod/` runs this core as the audio service, and the System UI is its client.
In host tests `system-ui/AudioHost` runs it in the System UI's process, on the
simulated backend. `//tests/system-ui:audio_ui_test` covers AUD-EXP-P01 to P06; see
`system-ui/README.md`. `python3 audio/mutate.py --ui` reverts the wiring rules
one at a time against that test.

## Open points, for step 4 and the owner

- **StreamGain:** AUD writes `Props.volume` on the stream node, in linear
  amplitude. It never writes `channelVolumes` (the client's own) and never uses
  the cubic mixer scale. Whether PipeWire keeps the two independent for every
  client type is to be shown on the real graph in step 4.
- **Unmuted window:** a new stream node is audible from its appearance until the
  session manager's hook (`meta-ivx`) has muted it: AUD knows no way to have
  another client's node created muted.
- **Master owner (decided 22 December 2026, IVX-AUD §14.1):** AUD writes master
  volume and mute, and `agl-service-audiomixer` is not started in the IVX image.
- **Reference policy:** `Config::reference()` takes the illustrative values of
  §6. Navigation suspends Nina there, so the §7 example, in which both duck
  media at once, runs on a variant in which they mix.

## The PipeWire backend

`PipeWire.h` puts the four AUD properties on a live graph (`IVX_AUDIO_BACKEND=pipewire`
in the System UI). Streams are playback nodes (`Stream/Output/Audio`); the
master is the default sink (`default.audio.sink` in the "default" metadata, else
the Audio/Sink with the highest `priority.session`). Writes are `Props.volume`
and `Props.mute`, never `channelVolumes`; the mute of a sound device's sink goes with
`Props.softMute`, or PipeWire applies the device's volume twice from then on. A command is confirmed when the node
reports the value back; a change with nothing pending is another writer. The pid
AUD binds on is `pipewire.sec.pid` (from the socket), never the
`application.process.id` a client claims. A lost daemon is retried every 500 ms;
each connection is a new epoch with a full snapshot. The graph's own plumbing
(any node with `node.link-group`: AGL's role loopbacks, filter chains) is never
taken for an application's stream, nor for the master.

A new stream has one mute that is not AUD's: the hook's, which comes some
milliseconds after the node, and under load hundreds. The hook then marks the
stream (metadata `ivx-aud`, key `muted`, the node's serial), and AUD is told of a
stream only when it is marked, so its own writes come after the hook's and the
hook undoes none of them. (Before, 10 of 12 runs on the emulator had the
hook's mute after AUD's unmute; the latest seen came at 0.275 s.) A stream
without the mark is told after 1 s, AUD mutes it, and `ivx-audiod` logs it: on an
image that has the hook this is a fault, with one exception. A session manager
that starts again leaves the streams that exist as they are (seen on image
`20261222235647`): it neither mutes them again nor marks them, and its earlier
marks are gone with it. An `ivx-audiod` that is running goes on; one that connects
after that is told of those streams after 1 s and logs them. A running one logs
one line when the marks' object goes and one when it is back.

`//audio:pipewire_test` runs it against a private daemon with a null sink, from
the pinned Ubuntu 24.04 packages (`bazel/pipewire_packages.bzl`, regenerated by
`tools/resolve_pipewire.sh`). That is **PipeWire 1.0.5**: host evidence, not the
image's 1.6.8. There is no session manager, so nothing is linked and nothing
runs; levels on a real sink are measured on the target. PW-10 drives the policy
core over that graph: the radio node is at its ducked gain before the prompt's
own stream is unmuted. `python3 audio/mutate.py --pw` reverts its rules one at
a time.

Running the System UI on the host with `pipewire` needs the pinned modules, not
the host's: set `PIPEWIRE_MODULE_DIR`, `SPA_PLUGIN_DIR` and `PIPEWIRE_CONFIG_DIR`
to the `noble_pipewire` repository (as `tests/system-ui/run-audio.sh` does).

`aud-access-check` (`access_check.cpp`) says what the process that runs it may
write in the graph: another client's stream, a role loopback, the hardware sink.
`--list` prints the streams and sinks. Run it as the user, and on the socket
(`PIPEWIRE_REMOTE`), in question.

`aud-graph-check` (`graph_check.cpp`) is AUD-EXP-P07 on a target: the policy
core drives the target's own PipeWire and WirePlumber, two tone streams of its
own play through WirePlumber's routing, and the default sink's monitor is
measured per tone, in blocks of 50 ms (whole cycles of both tones). Its
second-writer check covers the two streams, the master and AGL's role loopbacks
(`*.loopback.sink.role.*`). A change on a stream or the master is AUD's only if
AUD has asked for that value since the last change it asked for; the session
manager's hook may mute a new stream as the first change of its mute, never
later, and the summary names it. So the tool fails beside a running `ivx-audiod`, which is a policy of
its own: stop that first. AUD never writes a loopback, so one that is not at
volume 1.0 and unmuted at any time in the run is WirePlumber's own role policy
at work. A run that saw no loopback at all fails too; `--no-role-loopbacks` is
for a graph that has none. `python3 audio/mutate.py --check` reverts these rules. Build it with the AGL SDK from a clean commit:

    audio/build-graph-check.sh <sdk-dir> <artifacts-dir>

This writes `<artifacts-dir>/ivx-hmi/<commit>/aud-graph-check` with
`aud-graph-check.sha256` and `BUILDINFO` (commit, machine, SDK version, compiler,
libpipewire). With an aarch64 SDK the three files go to
`<artifacts-dir>/ivx-hmi/<commit>/aarch64/`. The build is reproducible: the same commit and SDK give the
same sha256. Then:

    # on the target:
    PIPEWIRE_RUNTIME_DIR=/run/pipewire ./aud-graph-check --out DIR
    PIPEWIRE_RUNTIME_DIR=/run/pipewire ./aud-graph-check --hook-check

    PIPEWIRE_RUNTIME_DIR=/run/pipewire ./aud-graph-check --own-client --out DIR

`--own-client` measures what AUD's writes are worth when the stream's own client
works against them. On the emulator image all three cases are BYPASSED: a ducked
stream that raises its `channelVolumes` is back at full level and AUD does not
see it; one that writes its mute or `Props.volume` back is audible at full level
once AUD has stopped writing the property (it reports degraded).

`DIR` must exist. Exit 0: every check passed; 1: a check failed; 2: the tool
could not run (no PipeWire, or `DIR` cannot be written).
