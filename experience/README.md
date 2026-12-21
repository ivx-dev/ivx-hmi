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
- It starts at Home with Nina expanded.
- An explicit selection of an eligible `full` or `external` presentation
  becomes a pending decision. It is applied only when feedback carrying the
  same decision ID and generation arrives.
- It denies unknown, disabled, failed and card targets.
- A newer selection, Home, a removal, a failure or a generation change fences
  the pending decision. Late or foreign acknowledgements are counted and
  ignored, never replayed.
- When the applied feature goes away, L8 selects Home.
- Home does not stop activities.
- Nina visibility is a separate layout intent. It never fences a selection
  and grants no capture.

What it does not do: preemption, audio focus, control binding, ontology. Those
are left for the Metis Director adapter, which will replace this
implementation behind the same interface. When it does, run the same contract
tests against it.

`scripts/bazel test //experience:reference_test` runs the contract tests
(L8-P01, P03–P05 at the boundary). The integrated L7 scenarios are in
[`tests/system-ui`](../tests/system-ui/main.cpp).
