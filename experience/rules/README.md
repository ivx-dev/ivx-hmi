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
- `pane_test`: the left pane's rules, below.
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

The second side window, the mirror of Nina's (ivx-docs HMI 20.11a, where an application opens, 20.11c, and who keeps the left, 20.11d): whose it is, how large the person wants it and how
large it is shown. **These rules have no reference in C++: they are the definition**, and `pane_test` holds them to
both written out once more. They are there when the host puts `pane_none` and `not_attending` beside `front(home)`;
without the two, no rule of the pane can fire and the 44 rules above are as they were.

| | Atoms | |
|---|---|---|
| State | `pane_none` or `pane(F, K, V, N)` | exactly one; `K` is `returns` or `stays`, `V` is `anytime`, `gives_way` or `parked_only`, `N` is `first`, `second` or `unranked` (`priority: 1`, `2`, none), all from `plugin.yaml`. The occupant is none of `shut`, `docked`, `up` |
| | `wants(folded)`, `wants(beside)`, `wants(over)` | with an occupant, exactly one: the size the person wants. Only a person's request changes it |
| | `attending`, `opened` or `not_attending` | exactly one: the person's attention is in the middle; it is there on a view that they opened and that would like all that is free (its tip is `full`) |
| Readings | `kind_is(K)`, `sight_is(V)`, `rank_is(N)` | with `ask_pane` and `claim_pane` |
| | `car_is(...)` | with `ask_pane`, `step` and `pane_asked` |
| | all that goes with `claim` | with `claim_pane` |
| Requests | `ask_pane(F)`, `claim_pane(F)` | a person opens the application or taps its tab; Nina's tool of it succeeded |
| | `step(larger)`, `step(smaller)`, `step(hide)` | two fingers on the pane, away from its edge or toward it; its fold button or a word to Nina |
| | `turned`, `turned_back` | the host's: the person's attention went to the middle; it has left it |
| | `view_opened`, `view_left` | the host's: the person opens a view in the middle whose tip is `full`; Home is there again and the view is a glyph |
| | `close(F)`, `gone(F)` | as for a card: the pane is nobody's |
| | `pane_asked` | after a change, and when a call or the car's state changes |
| Conclusions | `shows(F, S)` with `why(R)`, or `shows_none` | `R`: `wanted`, or what holds it under what is wanted: `barred`, `in_call`, `attention`, `room` |
| | `in_middle(F)`; `to_middle(G)` | of `ask_pane(F)`: the pane is taken and it opens in the middle; `G`, which had the pane, goes on there |
| | `moved` or `unmoved`; `kept(F)`, `denied(F)` | of a step; of `ask_pane` and `claim_pane` |

**What is shown** is the least of what the person wants and what the living causes allow, asked in this order:

| | shown | `why` |
|---|---|---|
| its picture is `parked_only` and the car is not known to be parked | folded away | `barred` |
| wanted beside the middle or over it, a view was `opened` there, and it `gives_way` (`on_full: fold`: a radio) | folded away | `room` |
| wanted folded away or beside the middle | as wanted | `wanted` |
| wanted over the middle, in a call | beside the middle | `in_call` |
| wanted over the middle, the person's attention in the middle | beside the middle | `attention` |
| wanted over the middle, nothing of these | over the middle | `wanted` |

**A step is a step from what the person sees, by one, or it is not taken** (`unmoved`): what is wanted never changes
where nothing would be seen of it.

| seen | `step(larger)` | `step(smaller)`, it `stays` | `step(smaller)`, it `returns` | `step(hide)` |
|---|---|---|---|---|
| folded away | beside | not taken | not taken | not taken |
| beside the middle | over, and the attention is with it; not taken in a call | folded away | not taken: no swipe takes it off the screen | folded away |
| over the middle | not taken | wanted beside | "not now": the attention is in the middle, what is wanted stays | folded away |
| `barred` | not taken | not taken | not taken | not taken |
| folded away for a view (`room`) | beside, and the view keeps its place | not taken | not taken | not taken |

`ask_pane(F)` of the occupant itself (its tab) brings it beside the middle when it was folded away. A new occupant
begins beside the middle. **Where another application opens** that would like the pane (20.11c, 20.11d): *an opening never takes the pane
from an occupant whose priority is the same or higher*, however large it is.

| the pane is | `F` is `first` (navigation) | `second` (a film, a radio) | `unranked` |
|---|---|---|---|
| nobody's, or nothing is seen of its occupant | the pane; the occupant leaves it | the same | the same |
| of one that is seen and `first` | the middle | the middle | the middle |
| of one that is seen and `second` | the pane; the occupant goes on in the middle | the middle | the middle |
| of one that is seen and `unranked` | the pane; the occupant goes on in the middle | the same | the middle |

So no opening takes navigation off the screen: it is one step smaller at most, beside what was opened. Only the person folds it away or closes it.

One whose picture may not be shown now is not opened at all. For Nina's (`claim_pane`) the priorities are the same: her word is the
person's. Where the occupant keeps the pane hers is a card in the middle (`claim_pane` becomes `claim`), and the pane steps aside for it as for any.

"Not now" (20.11a, cause c) is no state of its own: navigation's step smaller says that the person's attention is in
the middle, and it ends as that does.

| The host keeps | and says to the rules |
|---|---|
| when the middle was last touched or spoken of; a card that came up there for the person or in Nina's answer to them | `turned` at each |
| that the person opened what is up in the middle | `view_opened` if its tip is `full`; no `turned_back` while the view is up and the pane is folded away for it (`room`); `view_left` when it is a glyph |
| T seconds (10 to begin with) since the last of these, or that the card they turned to is closed | `turned_back` |
| that a finger is down, and T seconds since the person's last step | nothing: it asks `pane_asked` and lays the answer out when neither holds; an answer with `why(barred)` or `why(in_call)` at once |

`pane_test` walks every state that three applications reach (a film that stays and is shown only when parked, a
navigation that returns, a radio that stays; once more with a second one that returns in place of the film, and once with one that stays and does not give way in place of navigation), with every request in it: one rule at most can fire at every step, the
state is sound, nothing is left between two rules, what is shown and what a step does are as the two tables say, and where one opens
(written out in C++ in the test, not read from the rules), what is wanted changes only by the person, and nothing takes
a taken pane by itself.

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

**The left pane** has changed since: on 26 December 2026, with 20.11c, 1,944 states and 388,800 requests in each of three
walks, no draw and nothing otherwise than the tables say. The rules were not taken out in turn again.

**The left pane**, on 24 December: 1,296 states and 254,016 requests in them, 45,792 of them steps; no draw, no state
that is not sound, nothing shown or stepped otherwise than the two tables say. All 48 rules of the pane fired. Each was
taken out in turn: 46 times `pane_test` failed; the two it cannot see are `pane_unable` and `claim_pane_unable`, which
only refuse. The 44 rules above are untouched by it: `rules_test` still walks its 108 states without a pane, and
`replay_test` and `equal_test` agree with the reference as before.

The pane under a host with a clock: [`../Pane.h`](../Pane.h) and its test. Not shown: with fingers; that is the shell's.
Not shown: the engine in a guest or on a board (tried from plain C++ on the build machine and with the image's SDK).

## Changing a rule

Change `experience.llp`, add or change a scene and its line in `sim/ends.txt`, then `experience/rules/build` and

    scripts/bazel test //experience/... --test_output=errors

A rule is written once over a class of cases, with its sentence. A case that needs a clock, a count or an order goes
to the host as a request, not into a rule.
