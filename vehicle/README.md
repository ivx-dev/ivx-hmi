# The vehicle, as IVX's parts see it

The Vehicle Observer (IVX-VEH §4.0) and the capability gateway, the way back, are not built yet. Here are their messages and a
stand-in for both, one process.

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
seat front_seat taken
                    or empty; driver_seat and rear_seat as well. Another word, or no line: nobody knows
gateway refuses     how it takes what is asked for of the air: nobody may set anything; `away`: nobody is there who carries
                    it out; `silent`: taken, and nothing follows. No such line: the zone has it 300 ms later
car parked          or ready, or driving. Anything else, or no such line: nobody knows
```

In the emulator the cabin's air and its seats are not the file's when `IVX_VEHICLE_BROKER` has the address of the KUKSA Databroker: then
it is what the simulated vehicle publishes there, and the answer says `CAR_AREA_SIMULATED`. `link/` reads it, with the
rules of the design (s-e069938d): eight paths and no other (`Cabin.h`), a number only when it was published while we
listened, for five seconds (a seat for three), none when the Databroker is away or hangs. A provider therefore publishes again and again.

| Environment | |
|---|---|
| `IVX_VEHICLE_BROKER` | `host:port` |
| `IVX_VEHICLE_BROKER_CA`, `_NAME` | the certificate's file and the name in it; without a file it is in the clear, for tests |
| `IVX_VEHICLE_BROKER_TOKEN` | the file of the token, which reads the eight paths and nothing else |
| `IVX_VEHICLE_BROKER_ACTUATE` | the file of the token that may `actuate` the three settable paths and nothing else (`Cabin.h`, `settable`). Without it nothing may be set |

What is asked for of the air (`AirSet`) goes to whoever provides that path in the Databroker, and the answer says only
whether it was handed on. What came of it is what the provider then publishes. Whatever the zone, only the driver's and the
passenger's temperature and the driver's fan can be set. On a real vehicle nothing is, until there is a gateway for one.

CMake builds it with `-DIVX_VEHICLE_BROKER=ON` (gRPC, Protobuf). The car's state and its place are not read
of the Databroker yet: the observer of a real car (M1).

Who sits where is for Nina's core alone, presence and never who; no plugin may ask it (ivx `scripts/check_addresses.py`),
and it is in no log. Each unbroken stretch of taken has a number of its own, given by the observer because only it sees
every change.

The area is asked of it. Whether the car is parked it tells Theia's State Management, twice a second,
and whoever needs that reads it there (IVX-EXP §9): IVI Core does (`ivi-core/node/CarWatch.h`), for IVI Experience. When nobody knows it says nothing: after 3 s State
Management is back at `RUNNING`, which counts as driving. That message has no word for a stand-in; only the log has it.

`lib/` and `proto/` are made by `vehicle/generate` from ivx's `manifests/vehicle_observer.art`, with State Management's messages from Theia, and committed; the workflow
"Generated files" makes them again and compares.

`link/` is the library of a process that has a connection of its own to the Databroker (ivx-docs IVX-VEH-002 §2.1): the
connection and what is heard (`Broker.h`, `Readings.h`), for the table of paths that the process hands in, and its test kit
(`Databroker.h`: the Databroker itself, a provider, a vehicle that carries out). `Requests.h` follows
what was asked for until the vehicle reports it, or something else, or nothing. It knows no zone and no seat.

### From another repository

A plugin in a repository of its own takes `vehicle/link` from here, and copies nothing.

- **Bazel.** Its `MODULE.bazel` has `ivx_hmi` and, because Bazel ignores the overrides of a dependency, the same
  `git_override` as ours for `ivx_toolchain`, `ivx` and `pero_theia`; and `register_toolchains("@ivx_toolchain//toolchain:all")`,
  or the machine's own compiler is taken. Our plugins it need not name. Then `@ivx_hmi//vehicle/link` (the connection) and
  `@ivx_hmi//vehicle/link:requests`; for tests and an application on the build machine `:databroker` (the Databroker and a
  simulated vehicle, `Databroker.h`), `:databroker_program` and `:testdata`.
- **CMake**, with the target's SDK: `add_subdirectory(<ivx-hmi>/vehicle/link vehicle_link)` and link `vehicle_link`.
- **A simulated vehicle repeats itself.** A value counts only when it is published again while the plugin listens, and for
  five seconds: one that is published once is never seen.
