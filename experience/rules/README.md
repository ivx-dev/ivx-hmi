# The Experience's policy as rules

What is in front, what becomes of the card that was there, whose card it is: [`experience.llp`](experience.llp), in
linear logic (the [metis language](https://github.com/metis-lang-dev/metis-lang)). A composition of its own: none of
Nina's rules are in it and it does not go through her Director. **Nothing of the System UI asks them yet.** They are
held to [`../Reference.cpp`](../Reference.cpp), which stays the only writer until both agree.

- `experience.rules` is what the engine loads. It is made from `experience.llp` with `build` and committed, so ivx-hmi's
  build needs no compiler of rules; `build --check` runs with [`nina.yml`](../../.github/workflows/nina.yml) and in
  `scripts/ci host`.
- [`Rules.h`](Rules.h) is the host's side of the engine: one request with its readings, run to rest, the answer. It puts
  each reading once and takes it away, takes away a request that no rule took (that is "denied"), and has a bound on the
  run. `snapshot` and `restore` take a decision back that did not come to be.
- `rules_test`: the scenes in [`sim`](sim) with their ends, and every state that three plugins can reach with every
  request in it: one rule at most can take it, the screen is sound after it, and the number of kinds of case that no rule
  takes is held.
- `replay_test`: `reference_test` and `cards_test` are run through [`../Recorder.h`](../Recorder.h), which writes what the
  reference was asked and answered, and [`replay.cpp`](replay.cpp) asks the rules the same. Each difference is printed
  with its case and the rule that fired. One that is known would be held in
  [`differences.txt`](differences.txt); there is none.
- `equal_test`: [`equal.cpp`](equal.cpp) gives the reference and the rules the same events in random walks and compares
  the open cards, their order, what has the screen and the answer after every one. Its host reads nothing of the
  reference, so it is also the host's part written out once, in about 120 lines.

## What the rules know

A plugin is a `feature`; the type is open, so a plugin arrives and leaves at run time and brings its own `shut(F)`.

| | Atoms | |
|---|---|---|
| State | `shut(F)`, `docked(F)`, `up(F)` | exactly one for every plugin; at most one is up |
| | `front(home)`, `front(settings)`, `front(card)` | exactly one; `front(card)` exactly when a card is up |
| | `by(F, person)`, `by(F, nina)` | who opened the card that is open |
| Readings | `call` or `no_call` | with every request |
| | `able(F)` or `unable(F)` | with a request for a plugin's card |
| | `at_settings` or `not_at_settings` | with `claim`: the settings have the screen, or are asked for and not shown yet |
| | `was(F)` or `was_none` | with `close_asked`: the card that was up before the settings |
| | `car_is(parked)`, `car_is(ready)`, `car_is(driving)` or `car_is(not_known)` | with `typing_asked` |
| Requests | `ask(F)`, `switch(F)`, `claim(F)` | a person opens it; its glyph or the dial; Nina's tool showed it |
| | `home_asked`, `dock_asked`, `close(F)`, `close_asked`, `settings_asked` | |
| | `rested(F)`, `faded(F)`, `gone(F)` | the host's: its time is over, its glyph goes, its plugin left |
| | `dials_asked`, `typing_asked` | after a change: what are the two dials for, may text be typed |
| Conclusions | `denied(F)`, `kept(F)` | refused; or up already, and its time starts anew |
| | `dials(home)`, `dials(settings)`, `dials(card)` or `dials_none`; `typing` or `no_typing` | the dials are for what has the screen and for nothing in a call; text only while the car is known to be parked |

A request of the `Experience` interface is one request here, with no choosing in the host: Select is `ask`, or `switch`
when it comes from a glyph or the dial; Dock is `dock_asked`; Close is `close(F)`, or `close_asked` when no card is
named.

## What the host keeps

Memory that needs a clock, a count or an order is the host's, and the host says it to the rules as a request. A list
and a clock are not what this language is good at.

| The host keeps | and says to the rules |
|---|---|
| the order of the open cards, the newest first; Nina's answer is the newest again | the dial's next or previous card as `switch(F)`, or `home_asked` at either end |
| when the card that is up was last used (90 s for Nina's, 180 s for a person's) | `rested(F)` |
| when a glyph last left the screen (600 s) | `faded(F)` |
| whether something of a plugin went on while its card was open, and that it has ended | `faded(F)`; and no `faded(F)` by time while it goes on |
| that there is room for four | `faded(F)` for the one that left the screen longest ago |
| the card that was up before the settings | `was(F)` with `close_asked` |
| a decision that waits for L7 | the request again when L7 has shown it; until then the state is as it was |

The protocol stays C++ and no rule is about it: epochs, decision numbers, fencing, feedback that is late or foreign,
Nina's panel, audio. What the dials are for and whether text is typed are rules; `replay.cpp` does not compare them
yet, `equal.cpp` does. `replay.cpp` gets the reference's answers only to compare them, and for
the protocol: which request was refused as old or foreign, and which decision L7 confirmed.

## What is shown

On 24 December 2026, with the engine of MODULE.bazel (metis-lang `ff9f8af`), on the build machine:

- **The reference's own cases**: 1,649,660 recorded inputs of `reference_test` and `cards_test`, with decisions that
  wait for L7 while the next request comes. No difference is left.
- **Random walks**: 1,500,000 events, a twelfth with a layout that fails, six plugins for four glyphs, time passing.
  No record differs, with what the dials are for and whether text is typed in it, and no answer. Every rule fired. (`equal_test` runs 150,000 of them; for more:
  `bazel-bin/experience/rules/equal_test experience/rules/experience.rules 3000 500`.)
- **Every state of three plugins** with every request: never two rules for one request, the screen always sound.

Can `equal_test` fail? Each of the 44 rules was taken out in turn: 40 times it failed. The four it cannot see are
`ask_unable`, `switch_unable`, `claim_unable` and `close_shut`: they only refuse, and a request no rule takes is
refused too. They are kept for their sentences, which say why.

Not shown: the engine in a guest or on a board (tried from plain C++ on the build machine and with the image's SDK).

## Changing a rule

Change `experience.llp`, add or change a scene and its line in `sim/ends.txt`, then `experience/rules/build` and

    scripts/bazel test //experience/... --test_output=errors

A rule is written once over a class of cases, with its sentence. A case that needs a clock, a count or an order goes
to the host as a request, not into a rule.
