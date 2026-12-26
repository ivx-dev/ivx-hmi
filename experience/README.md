# ivx-experience (L8)

The first executable IVX Experience, per
[Experience Foundation v0.1](https://github.com/ivx-dev/ivx-docs/blob/main/design/IVX-EXP/IVX_Experience_Foundation_v0.1.md).
Plain C++ with no Qt, so it builds and tests on its own. It is linked into the
System UI host process for now; process placement is still an open question.

- [`Experience.h`](Experience.h) holds the logical contract (§4): registry
  input, intent, decision, feedback and projection. These are values, not a
  wire schema, and their meaning is asynchronous: decisions and projections
  go to sinks, and feedback comes back later.
- [`Reference.h`](Reference.h) / [`Reference.cpp`](Reference.cpp) hold the
  deterministic reference implementation (§3). It owns the desired experience
  and is the only decision producer.

What the reference implementation does:
- It starts at Home with Nina expanded. Each reference instance has a stable
  process-local session epoch. Projection revisions increase within that session.
  Registry input has its own increasing revision. Replays and older snapshots
  cannot change eligibility or invalidate a decision.
- An explicit selection of an eligible `full` or `external` presentation
  becomes a pending decision. It is applied only when feedback carrying the
  same session, decision ID and generation confirms the target and a measured
  layout revision. An absent observation means unavailable. An observed empty
  identity means Home.
- It denies unknown, disabled, failed and card targets.
- A newer selection, Home, a removal, a failure or a generation change fences
  the pending decision. Late or foreign acknowledgements are counted and
  ignored, never replayed.
- When the applied feature goes away, L8 marks the last confirmed identity
  invalid (`appliedValid == false`) and requests Home. A failed Home leaves
  the experience unavailable until another selection succeeds. Only a matching
  acknowledgement confirms Home.
- Home does not stop activities.
- Nina visibility has its own pending decision. Its feedback checks the
  observed visibility independently of foreground selection. It grants no capture.

The open cards (IVX-HMI 20.5, ported from Nina Live; [`cards_test.cpp`](cards_test.cpp)):
- `Projection::stack` is the record: the plugins whose expanded card is open, the newest first, at most four, with who
  opened each and which one is up. It says what L7 has confirmed. `record` rises when it changes, and a request that
  names an older one is refused.
- The card that is up goes back to Home 90 s after its last use, 180 s when the person opened it. It keeps its glyph.
  A card of hers that is up is the person's from when they open it.
  A docked card goes when its thing ends (`active`), or ten minutes after it was last up when nothing of it went on.
  Not known (its process is away) ends nothing.
- `claim` is Nina's: her tool's card comes up. While a call has the screen, or settings are up, it is a glyph only. A
  number that is not higher, an ended id and a claim for another epoch change nothing.
- `Next` and `Previous` go along the stack with Home between its ends; `Close` stops nothing.
- Whether the car is parked (`car`) decides one thing here: `text`, whether text may be typed.
- It has no timer of its own: L7 calls `tick` each second and `use` at a touch.

[`Borders.h`](Borders.h) is the function of IVX-HMI 20.11b: what a step to the left or the right on a window does to the two borders between
the left window, the middle and Nina. `borders_test` walks every state with every step.

The policy as rules, held to this implementation: [`rules`](rules/README.md). Of these only the left pane's are asked, by
[`Pane`](Pane.h): it holds the pane's state in the rules, gives them the car, the call and what the person turned to last, and asks after
each change whether one that waits has the pane now. It keeps the two times of IVX-HMI 20.11a, ten seconds each: how long the person's
attention stays in the middle after its last sign, and how long the pane does not grow back by itself after a step of theirs. Only that way back waits: a card in answer to the person, a
picture that may not be shown and a call act at once. Each new answer,
whose the pane is and its size, goes to one sink; the finger that is down is the shell's. `pane_host_test` walks it scene
by scene and at random, and `layout_test` beside the layout's reference model of 20.11e, step by step the same screen:
`layout_scenes.py` writes its scenes from ivx-docs and says where the product is meant to be another. The System UI asks it by [`PaneKeeper`](../system-ui/PaneKeeper.h).

Begun, and used by nothing in the car yet:
- `shown(false)` and `shown(true)`: L7's process is away, or there again (EXP-T33, [`screen_lost_test.cpp`](screen_lost_test.cpp)).
  Nothing counts as shown and no request is taken until the new one has shown Home. The System UI is still one process
  with L8, so nobody says it; the rules do not know it.
- [`Choices.h`](Choices.h): a choice that a service offers the person, chosen by voice, touch or a dial with the same id
  and admitted once (EXP-T15); a question of Nina's is answered by her core alone, a hand's pick is carried to it; expired or another person's it is refused and nobody is told (EXP-T16). No screen shows
  one, and no dial or voice is bound to it.
- [`Offer.h`](Offer.h): what the Presenter shows, joined with what L8 decided about it, whichever comes first
  (IVX-PLT-002 4). Options can be pressed only while both are there and are about the same presentation, session, activity,
  person, policy and revision; a press names the face it was made on. The decision comes from `Choices`. Its test with a
  window and a Presenter's process is PLT-COM-T03 in [`tests/dial`](../tests/dial/README.md).
- [`Lease.h`](Lease.h): whose a dial is: the native thing's in front, or for a bounded while Nina's (IVX-EXP 7.4). A dial that
  the person keeps, a call or a background task gives her none (EXP-T10); when she dies or the person cancels it is at once
  for what is in front then (EXP-T12, T13). That a turn waits for the dial's face is the next step's, not its.
- [`Attention.h`](Attention.h): which activity is in front when several want to be (IVX-EXP 5.1): each source's claims in
  their order, frozen at a tick and ranked by `attention/`. A policy gives each kind of claim its rank and says who may make
  it; an unknown rank is refused and the policy before stays (EXP-T35). A source holds eight claims at most, so a flood
  takes no other's place (EXP-T34). After an interruption the latest native activity that is still there is in front, else
  Home (EXP-T14). What was chosen may end before it is shown: `holds` is asked just before.

What the reference does not do: preemption (begun: `Attention`), control binding (begun: `Lease`), ontology. Audio focus
is the audio service's; it is only observed here. The rest is left for the Metis Director adapter, which will replace this
implementation behind the same interface. When it does, run the same contract
tests against it.

`scripts/bazel test //experience:reference_test` runs the contract tests
(L8-P01, P03–P05 at the boundary). The integrated L7 scenarios are in
[`tests/system-ui`](../tests/system-ui/main.cpp).

## Attention selection (`attention/`)

The preference step of IVX-EXP §5.1, moved here unchanged from
[ivx-experience](https://github.com/ivx-dev/ivx-experience) 881b437 so that L8
lives in one place (IMP §2).

- [`policy.hpp`](attention/policy.hpp) / [`policy.cpp`](attention/policy.cpp):
  `ivx_select` takes a frozen cut of up to 64 claims, already reconciled by the
  caller, and returns the winner. Rank, incumbent, source and claim ID decide it,
  independent of delivery order. Invalid or duplicate entries reject the cut.
  Expiry uses the injected clock. No result grants capture, vehicle access or
  permission to dispatch an operation. The C ABI is a private host test control.
- `scripts/bazel test //experience/attention/...` runs `policy_test` (every
  delivery order of a four-claim cut, expiry, incumbent, rejects) and
  `fuzz_test` (order independence on 10000 seeded random cuts). The pinned GCC
  toolchain has no sanitizer runtimes, so these run without them.
- [`fuzz-sanitizers.sh`](attention/fuzz-sanitizers.sh) builds `fuzz.cpp` with
  clang's libFuzzer under ASan and UBSan and runs the old stress bounds
  (`-runs=10000 -max_len=400 -seed=42`). It is outside the pinned toolchain and
  not part of `scripts/ci host`. The hosted job
  [`fuzz.yml`](../.github/workflows/fuzz.yml) runs it nightly and on changes
  under `experience/attention/`.
- [`replay.py`](attention/replay.py) is the M0 host simulator. The
  [ivx](https://github.com/ivx-dev/ivx) workspace runs it with its scenarios,
  fixtures and expected traces and the IVX-API oracle. It loads the reducer
  from `IVX_POLICY_LIB`, a shared library the caller builds from `policy.cpp`.

The reference implementation above does not call `ivx_select` yet.
