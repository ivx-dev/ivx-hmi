# The dial path (M0-AC05)

One rotary turn in a Qt window reaches the simulated radio as one request, and the panel shows the radio's
authoritative result. It runs in one host process plus the radio feature's own child process. Host evidence only.

    wheel or key → rotary → PhysicalEvent → Shell (L7, with L8's binding) → TuneStep → radio double
    panel ← Projection ← the feature's process ← the station the Shell holds ← RadioChange, TuneOutcome

| Part | Bazel label | |
|---|---|---|
| L8's policy | `//experience/attention:policy` | production |
| The panel and its plugin | `//features/radio:libradio-app.so` (`RadioPanel.qml`) | production |
| The feature's process | `//features/radio:radio-backend` | production |
| The projection (validity, order, scope) | `//features/radio:scaffold` (`Projection.h`) | production, generated |
| Feature registry | `//ivi-core:ivi-core` | production |
| Contract types | `//framework:wire` | production, generated |
| Mailboxes, generated nodes and routes | `@pero_theia//platform/runtime`, `@ivx//sitl/native:nodes` | production runtime and generator |
| Shell, L8's binding and peripheral-host handlers; the radio and map doubles | `@ivx//sitl/native:fixture` | the M0 host composition, the one S01–S08 use; not a target service |
| The composition's driver | `@ivx//sitl/native:rig`, `:bridge`, `:dial_sitl` | test only |
| The rotary, the presenter, the window | `:native` (`main.cpp`) | test only |

The presenter has no rule: it gives the projection what the Shell holds, or withdraws it when the Shell holds
nothing. The Shell's station changes with the radio's `RadioChange`, which the radio sends before the `CONFIRMED`
outcome that names the same state revision; the test looks at the panel once both have been taken, and checks that
the outcome's revision is the station's.

- `:dial_test`: a turn each way is confirmed and shown; a repeated turn, an acknowledged but unconfirmed request and
  a turn after the grant's end never move the frequency to the requested one.
- `:shortcut_test`: the control. The presenter shows the requested frequency at once, and the same checks fail.
- `:presenter_test`: PLT-COM-T03. A fake Presenter, a process of its own ([`presenter.cpp`](presenter.cpp)), offers a choice in
  the same window, by [`Offer`](../../experience/Offer.h) and [`Choices`](../../experience/Choices.h): the view or its decision
  first, options that change under a finger, a press that is still in the queue, the Presenter hung, killed and there again.
  The dial tunes the radio all the while. No Nina is behind it and the lines are not her wire; the options are plain
  rectangles, no screen of the car; `Offer` and `Choices` are linked by this test alone.

- `:lines_test`: `dial_host --lines` below.

## `--lines`: driven by another process

For a test that has Nina's real core (EXP-T15). `Offer`, `Choices` and a painted window; no radio, no dial of M0-AC05. One JSON
object a line, taken in the order read; it ends with its input. `sh tests/dial/run.sh <dial_host> --lines` starts it offscreen.

| In | |
|---|---|
| `{"view": {presentation, session, activity, profile, policy, revision, text, options: [{id, text}]}}` | the first one's profile and policy are the window's |
| `{"decide": {"choice", "owner", "options": [id], "for_ms"}}`, with `"answers": "owner"` for a question of Nina's | L8's; it is about the view with the same options that is there, or else the next that comes |
| `{"said": {"choice", "option"}}` | by voice; needs no face |
| `{"touch": {"option"}}` | a finger on the window, where that is painted |
| `{"turn": N}`, `{"press": true}` | the dial's mark, from the first option; its press takes only what is painted |
| `{"closed": {"choice"}}` | its owner took it back |
| `{"answered": {"choice", "option", "by"}}`, `{"not_taken": {"choice", "option", "reason"}}` | her core's word, for a choice that its owner answers |

| Out | |
|---|---|
| `{"ready": true}` | nothing is read before it |
| `{"admitted_choice": {"choice"}}`, `{"refused_choice": {"choice", "reason"}}` | to `decide` |
| `{"face": {"choice", "painted", "options"}}`, `{"face": null}` | it is painted; it is gone, also when its time is over |
| `{"admitted": {"choice", "option", "by"}}`, then `{"carried": {"choice", "option"}}` | `by`: voice, touch, dial |
| `{"carried": {"choice", "option", "by"}}`, later `{"chosen": {"choice", "option", "by"}}` | for a choice that its owner answers: never `admitted`; `chosen` is what `answered` said; its `tapped` is `touch` or `dial` when it is the carried pick. A `refused` with `"carried": true` is what she did not take, and the face comes again |
| `{"refused": {"choice", "option", "by", "reason"}}` | `choice` is empty for a touch or a press with no face |
| `{"ignored": {"line", "reason"}}` | a line that cannot be followed |

The car's own decision names the view it is about; here the options do. The window's options are plain rectangles, no screen
of the car.

By hand, after `scripts/bazel build //tests/dial/...`, with a display (`$libs` is the binary's own RUNPATH, as in
`run.sh`; `f=bazel-bin/features/radio`):

    LD_LIBRARY_PATH=$libs bazel-bin/tests/dial/dial_host $PWD/$f/libradio-app.so $f/scaffold/manifest.json \
        $PWD/$f/radio-backend --interactive

The wheel or the up and down keys are the rotary. The fixture's clock stands still, so the grant does not end; the
radio double keeps 16 requests and refuses the next as `BUSY`.
