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
| `Simulated.h/.cpp` | The simulated backend, driven by tests |
| `policy_test.cpp` | `//audio:policy_test` |

```sh
scripts/bazel test --lockfile_mode=error //audio/...
```

## What the core guarantees

- **Roles:** a role comes from trusted registration (application to role in
  `Config`), never from the caller.
- **Grants:** a request gets Pending, Delayed or Denied in its reply, never
  Active. The lease becomes Active, with a GAIN notice, only after the backend
  has confirmed everything it needs:
  - every stream it ducks is at its new gain;
  - every stream it pauses is silent (idle, or muted);
  - its own stream is unmuted, if it is bound.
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
  - A pending lease is revoked when it is not Active by `confirmTimeout`, plus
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
- **Binding:** a stream node binds to a registration when both the token
  (`ivx.aud.stream`) and the pid match. With no token, it binds only when the
  pid has exactly one unbound registration.
  - A token is not authentication. Every application runs as `agl-driver`, so
    pid and application name identify a client only as far as the launcher that
    started it vouches for them.
- **Second writer:** an outside change to a property AUD owns is published.
  - On the first change, AUD re-applies its value once.
  - On a second change, AUD reports degraded and stops writing until the backend
    restarts. New requests are denied while it is degraded.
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

## Open points, for step 4 and the owner

- **StreamGain:** AUD writes `Props.volume` on the stream node, in linear
  amplitude. It never writes `channelVolumes` (the client's own) and never uses
  the cubic mixer scale. Whether PipeWire keeps the two independent for every
  client type is to be shown on the real graph in step 4.
- **Unmuted window:** a new stream node is audible from its appearance until
  AUD's mute is confirmed. Step 4 should create nodes muted, with a WirePlumber
  hook.
- **Master owner:** MasterGain and MasterMute stay in the interface. Who owns the
  master is an open decision; agl-service-audiomixer writes it today from VSS,
  and under the second-writer rule that write would make AUD degraded.
- **Reference policy:** `Config::reference()` takes the illustrative values of
  §6. Navigation suspends Nina there, so the §7 example, in which both duck
  media at once, runs on a variant in which they mix.
