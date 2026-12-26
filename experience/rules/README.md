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
- `pane_test_0` to `pane_test_3`: the left pane's rules, below.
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

## The left pane

The second side window, the mirror of Nina's (ivx-docs HMI 20.11a to 20.11e): whose it is, how large the person wants it and how
large it is shown. **These rules are the definition**: `pane_test` holds them to all of this written out once more, and `layout_test`
(in `experience/`) holds them, under their host, to the layout's reference model of 20.11e. They are there when the host puts `pane_none`
beside `front(home)`; without it no rule of the pane can fire and the 44 rules above are as they were.

| | Atoms | |
|---|---|---|
| State | `idle(F)`, `pane(F, K, V, N)`, `waits(F, K, V, N, S)` or `away(F, K, V, N, S)` | of every application exactly one: it asks for nothing; it has the pane; it is open and another has the pane; the person put it away and another has the pane. `K` is `returns` or `stays`, `V` is `anytime`, `gives_way` or `parked_only`, `N` is `first`, `second` or `unranked` (`priority: 1`, `2`, none), all from `plugin.yaml`; `S` is the size that the person wants it to have |
| | `pane_none` | there is no `pane(...)`. The one that has the pane is none of `shut`, `docked`, `up` |
| | `wants(beside)`, `wants(over)` | with a pane, exactly one. Only a person's request changes it |
| | `stance(here)`, `stance(put_away)`, `stance(set_aside)` | with a pane, exactly one: nothing; folded away until they ask for it; "not now", folded away until they are done with what they turned to |
| Readings | `kind_is(K)`, `sight_is(V)`, `rank_is(N)` | with `ask_pane` and `claim_pane` |
| | `car_is(...)` | with these, `seat_asked`, `step` and `pane_asked` |
| | `middle_turned` or `middle_quiet` | with `step` and `pane_asked`: the person's attention is in the middle, or not |
| | `room_asked` or `no_room_asked` | with `ask_pane`, `claim_pane`, `step` and `pane_asked`: what is up there would like all that is free (its tip is `full`) and was turned to after the occupant was last asked for |
| | `earlier` or `later` | with `seat_asked`: opened before the occupant, or after it |
| Requests | `ask_pane(F)`, `claim_pane(F)` | a person opens the application or taps its tab; Nina's tool of it succeeded: her word is the person's |
| | `step(larger)`, `step(smaller)`, `step(hide)` | two fingers on the pane, away from its edge or toward it; its fold button or a word to Nina |
| | `seat_asked(F)` | the host's, of each that waits, after a change: does it have the pane now? |
| | `quiet` | the host's: the person is done with what they turned to |
| | `close(F)`, `gone(F)`; `given_up(F)` | of the occupant, as for a card: the pane is nobody's; of one that waits or was put away |
| | `pane_asked` | after a change, and when a call or the car's state changes |
| Conclusions | `shows(F, S)` with `why(R)`, or `shows_none` | `R`: `wanted`, or what holds it under what is wanted: `barred`, `not_now`, `room`, `in_call`, `attention` |
| | `in_middle(F)`; `to_middle(G)` | the pane is taken, and `F` is in the middle and waits; `G`, which had the pane, goes on there and waits |
| | `moved` or `unmoved`; `to_pane`; `kept(F)`, `denied(F)` | of a step, and of a tab that brought it back; the person's attention is with the pane now; of `ask_pane` and `claim_pane` |

**What is shown** is the least of what the person wants and what the living causes allow, asked in this order:

| | shown | `why` |
|---|---|---|
| its picture is `parked_only` and the car is not known to be parked | folded away | `barred` |
| put away | folded away | `wanted` |
| set aside | folded away | `not_now` |
| room is asked, and it `gives_way` (`on_full: fold`: a radio) | folded away | `room` |
| wanted beside the middle | beside | `wanted` |
| wanted over the middle, in a call | beside | `in_call` |
| wanted over the middle, the person's attention in the middle | beside | `attention` |
| wanted over the middle, nothing of these | over the middle | `wanted` |

**A step is a step from what the person sees, by one, or it is not taken** (`unmoved`).

| seen | `step(larger)` | `step(smaller)` | `step(hide)` |
|---|---|---|---|
| folded away, for whatever reason | not taken: its tab brings it back | not taken | not taken |
| beside the middle | over, and the attention is with it; not taken in a call | put away; not taken if it is `first`: no swipe takes navigation off the screen | put away if it `stays`, "not now" if it `returns` |
| over the middle | not taken | beside, and it stays so | as above |

**Who has the pane.** It is free when it is nobody's, when the person put its occupant away, and when the occupant's picture may not be
shown now; that one waits. *An opening never takes the pane from an occupant whose priority is the same or higher*: it waits, in the
middle. From a lower priority it takes it, and that one goes on in the middle and waits. **One that waits has the pane as soon as it may**
(`seat_asked`): when it is free, or its occupant is of a lower priority, or of the same and was opened later (a film whose car stands
again, and the radio that waited for it). So what the system changes it changes back, and what the person closes leaves the pane to who was
there before. "Not now" is no way to free it: navigation is back in a moment.

One whose picture may not be shown now is not opened at all. A new occupant begins beside the middle.

| The host keeps | and says to the rules |
|---|---|
| in which order they were opened, when each was last asked for, and what in the middle was turned to last | `earlier` or `later`; `room_asked` |
| what is on top in the middle: what was turned to there last, if it lies there now and may be shown; else Home. So a film goes to its card on Home when the car moves, and is on top again when it stands if nothing was turned to meanwhile | nothing: it says it to the shell with the answer |
| that a turn cannot wait (navigation's to say; no plugin does yet) | `quiet`, if it was folded away for now |
| when the middle was last touched or spoken of, Home was asked for, the fold button was used, or a card came up there for the person or in Nina's answer to them; T seconds (10 to begin with) since, or that the card they turned to is closed | `middle_turned` until then; `quiet` |
| that a finger is down, and T seconds since the person's last step | nothing: it asks `pane_asked` and lays the answer out when neither holds; an answer with `why(barred)` or `why(in_call)` at once |
| that one which waits is no longer open in the middle | `given_up(F)` |

`pane_test_0` to `_3` walk every state that three applications reach (a film, navigation and the radio; navigation, Android Auto and the
radio; a film, one without a priority and the radio; navigation and two without a priority) with every request in it: one rule at most can
fire at every step, the state is sound, nothing is left between two rules, and the state and the answer are what is written in the test.
From every state, those that wait are asked for in two orders: the same one has the pane, and none waits for a lower priority.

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

**The left pane**, on 26 December 2026, with 20.11e: 13,836 states and 3.2 million requests in the four walks, no draw and nothing
otherwise than written in the test. The rules were not taken out in turn again, as they had been on 24 December.

The pane under a host with a clock: [`../Pane.h`](../Pane.h) and its test. Not shown: with fingers; that is the shell's.
Not shown: the engine in a guest or on a board (tried from plain C++ on the build machine and with the image's SDK).

## Changing a rule

Change `experience.llp`, add or change a scene and its line in `sim/ends.txt`, then `experience/rules/build` and

    scripts/bazel test //experience/... --test_output=errors

A rule is written once over a class of cases, with its sentence. A case that needs a clock, a count or an order goes
to the host as a request, not into a rule.
