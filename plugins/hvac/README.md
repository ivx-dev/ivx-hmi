# The car's climate (plugin 3, `system.hvac`)

The cabin's air, for the screen and for Nina: what is measured in the cabin, what is set by zone, the driver's fan;
no more is read of a vehicle (s-e069938d `models/vehicle/allowlist.yaml`). A zone's temperature and fan are set through the
vehicle's gateway (ivx `manifests/vehicle_observer.art`), which takes three settings, of a simulated vehicle only: the
driver's and the passenger's temperature and the driver's fan. Simple on purpose: the owner's own climate plugin replaces it.

A request is `ASKED` before it is answered, and ends by what the vehicle says: `CONFIRMED` when it reports the value,
`REFUSED` when the gateway does not take it, `NOT_SEEN` after three seconds, `OVERTAKEN` when something else is
set meanwhile or later. So Nina says that it is done when it is. `set_reach` and `fan_reach` say how far a setting can be
moved, which her rules read before anything is sent: `FIXED` is what the gateway does not let set. The plugin itself
answers `PLUGIN_REFUSED` to such a request, and to one for a setting the car says nothing of, and hands neither on. Warmer
and cooler are a degree.

| Written by hand | What |
|---|---|
| `system/hvac/package.art` | the model. After a change: `plugins/generate plugins/hvac` |
| `apps/HvacPlugin/impl/` | the process: asks the Vehicle Observer each second, five times a second while a request is open, and tells a change |
| `apps/HvacView/impl/`, `qml/` | the view: `Card` (Nina Live's Sensors card, folded), `Panel` (a tile a zone), `Air`, the words for both |
| `nina/` | her tools, `hvac_now`, `hvac_set`, `hvac_warmer`, `hvac_cooler` and `hvac_fan`, their rules (`plugins/build-rules hvac`), and her prompt |
| `tests/node-plugin/own/hvac.cpp` | its own test, beside the check that every plugin has |

A number that is not known is absent, in the state, on the screen and for Nina: never 0, and never the last one after
the observer has stopped answering.

Not there yet, and what each waits for:

- a real vehicle: the Vehicle Observer itself. Until then `//vehicle` has its stand-in, by a file or the emulator's
  Databroker (`vehicle/README.md`), and `stand_in` says so to the screen and to Nina
- a touch that sets something: with the web card

```sh
scripts/bazel test --lockfile_mode=error //tests/node-plugin:hvac_test //tests/node-plugin:hvac_own_test
scripts/with-nina hvac
```
