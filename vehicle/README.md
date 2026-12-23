# The vehicle, as IVX's parts see it

The Vehicle Observer (IVX-VEH §4.0) is not built yet. Here are its messages and a stand-in.

`vehicle-standin` answers at the observer's address (ivx `manifests/addresses.yaml`) for tests and the emulator. It reads
no vehicle: each answer says `CAR_AREA_STAND_IN`, its log begins with that, and who shows the place says so too. **It is
never part of an image for a car.**

It says what the file named by `IVX_VEHICLE_STANDIN` says, read again each time; without it the car is in Oslo and nobody
knows whether it stands:

```
area 485 23         tenths of a degree: Paris. `area none`: nobody knows where the car is
air driver - 21.5 40
                    a zone: measured, set, fan in percent; `-` for what is not known. `air none`: nothing is.
                    As in a vehicle, only `cabin` is measured, `driver`, `passenger` and `rear` have what is set,
                    and the driver has the one fan; anything else is left out
car parked          or ready, or driving. Anything else, or no such line: nobody knows
```

The area is asked of it. Whether the car is parked it tells Theia's State Management, twice a second,
and whoever needs that reads it there (IVX-EXP §9): IVI Core does (`ivi-core/node/CarWatch.h`), for IVI Experience. When nobody knows it says nothing: after 3 s State
Management is back at `RUNNING`, which counts as driving. That message has no word for a stand-in; only the log has it.

`lib/` and `proto/` are made by `vehicle/generate` from ivx's `manifests/vehicle_observer.art`, with State Management's messages from Theia, and committed; the workflow
"Generated files" makes them again and compares.
