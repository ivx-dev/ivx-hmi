# The car's climate (plugin 3, `system.hvac`)

The cabin's air, for the screen and for Nina: what is measured in the cabin, what is set by zone, the driver's fan;
no more is read of a vehicle (s-e069938d `models/vehicle/allowlist.yaml`). The plugin is connected to the KUKSA Databroker
itself (`//vehicle/link`; what its image tells it: `vehicle/README.md`), and nobody else sets these signals: the driver's and
the passenger's temperature and the driver's fan (`impl/Signals.h`; ivx `manifests/addresses.yaml`, `vehicle`), of a simulated
vehicle only. Simple on purpose: the owner's own climate plugin replaces it.

A request is `ASKED` before it is answered, and ends by what the vehicle says: `CONFIRMED` when it reports the value,
`REFUSED` when nobody takes it, `NOT_SEEN` after three seconds, `OVERTAKEN` when something else is
set meanwhile or later. So Nina says that it is done when it is. `set_reach` and `fan_reach` say how far a setting can be
moved, which her rules read before anything is sent: `FIXED` is what the car does not let set, or this image has no token for. The plugin itself
answers `PLUGIN_REFUSED` to such a request, and to one for a setting the car says nothing of, and hands neither on. Warmer
and cooler are a degree.

| Written by hand | What |
|---|---|
| `system/hvac/package.art` | the model. After a change: `plugins/generate plugins/hvac` |
| `apps/HvacPlugin/impl/` | the process: looks each second at what the vehicle reports, five times a second while a request is open, and tells a change |
| `apps/HvacView/impl/`, `qml/` | the view: `Card` (Nina Live's Sensors card, folded), `Panel` (a tile a zone), `Air`, the words for both |
| `nina/` | her tools: `hvac_now`, `hvac_set`, `hvac_warmer`, `hvac_cooler`, `hvac_fan`, `hvac_air_flow`, and the cabin's switches `hvac_recirculation`, `hvac_front_defroster`, `hvac_rear_defroster`, `hvac_power`, `hvac_automatic`, `hvac_sync`, `hvac_max_defrost`; their rules (`plugins/build-rules hvac`), and her prompt |
| `tests/node-plugin/own/hvac.cpp` | its own test, beside the check that every plugin has |

A number that is not known is absent, in the state, on the screen and for Nina: never 0, and never the last one after
the Databroker has stopped answering.

Air flow and the switches are in the model and in `nina/` for the climate plugin that takes this one's place. This one has no signal
for them: their reach is `FIXED`, and Nina says that they cannot be changed from here.

Not there yet, and what each waits for:

- a real vehicle: an image that says `IVX_VEHICLE_KIND=vehicle`, and its gate for a token that may set. Until then
  `stand_in` says to the screen and to Nina that it is a simulated one's
- a touch that sets something: with the web card

```sh
scripts/bazel test --lockfile_mode=error //tests/node-plugin:hvac_test //tests/node-plugin:hvac_own_test
scripts/with-nina hvac
```
