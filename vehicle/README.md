# The vehicle, as IVX's parts see it

The Vehicle Observer (IVX-VEH §4.0) is not built yet. Here are its messages and a stand-in.

`vehicle-standin` answers at the observer's address (ivx `manifests/addresses.yaml`) for tests and the emulator. It reads
no vehicle: each answer says `CAR_AREA_STAND_IN`, its log begins with that, and who shows the place says so too. **It is
never part of an image for a car.** Oslo, unless the file that `IVX_VEHICLE_STANDIN` names has another area, read at
every question:

```sh
echo "485 23" > "$IVX_VEHICLE_STANDIN"     # tenths of a degree: Paris
echo none > "$IVX_VEHICLE_STANDIN"         # nobody knows where the car is
```

`lib/` and `proto/` are made by `vehicle/generate` from ivx's `manifests/vehicle_observer.art` and committed; the workflow
"Generated files" makes them again and compares.
