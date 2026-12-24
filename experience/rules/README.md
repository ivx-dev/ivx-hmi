# The Experience's policy as rules

What is in front, what becomes of the card that was there, whose card it is: [`experience.llp`](experience.llp), in
linear logic (the [metis language](https://github.com/metis-lang-dev/metis-lang)). **Nothing of the System UI asks them
yet.** They are held to [`../Reference.cpp`](../Reference.cpp), which stays the only writer until both agree.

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
  with its case and the rule that fired. The known ones are in [`differences.txt`](differences.txt), held exactly.

What `replay.cpp` does as the host, and no rule does: the clock, the order of the open cards and which glyph leaves when
there are too many, Next and Previous, the card that was up before the settings, `Dock` with no card up, a decision that
waits for L7. It gets the reference's answers only to compare them, and for the protocol: which request was refused as old
or foreign, and which decision L7 confirmed. The dials, Nina's panel, the car's state and audio are not compared: no rule
is about them yet.

After a change of `experience.llp`: `experience/rules/build`, then

    scripts/bazel test //experience/... --test_output=errors
