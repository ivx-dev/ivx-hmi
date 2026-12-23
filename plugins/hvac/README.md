# The car's climate (plugin 3, `system.hvac`)

The cabin's air, for the screen and for Nina: what is measured in the cabin, what is set by zone, the driver's fan;
no more is read of a vehicle (s-e069938d `models/vehicle/allowlist.yaml`). It only reads. Simple on
purpose: the owner's own climate plugin replaces it. Who may ask for what is not here but in Nina's cabin rules.

| Written by hand | What |
|---|---|
| `system/hvac/package.art` | the model. After a change: `plugins/generate plugins/hvac` |
| `apps/HvacPlugin/impl/` | the process: asks the Vehicle Observer each second, tells a change |
| `apps/HvacView/impl/`, `qml/` | the view: `Card` (Nina Live's Sensors card, folded), `Panel` (a tile a zone), `Air`, the words for both |
| `nina/` | her one tool, `hvac_now`, and her prompt |
| `tests/node-plugin/own/hvac.cpp` | its own test, beside the check that every plugin has |

A number that is not known is absent, in the state, on the screen and for Nina: never 0, and never the last one after
the observer has stopped answering.

Not there yet, and what each waits for:

- a real vehicle's or the emulator's Databroker: the Vehicle Observer itself. Until then `//vehicle` has its stand-in
  (`vehicle/README.md`, the lines `air`), and `stand_in` says so to the screen and to Nina
- any deed (warmer, cooler, set, the fan): Nina's port with a deed for each zone, and the vehicle's gateway
  (s-c79583d8 `steps/cabin-deeds.md`)

```sh
scripts/bazel test --lockfile_mode=error //tests/node-plugin:hvac_test //tests/node-plugin:hvac_own_test
scripts/with-nina hvac
```
