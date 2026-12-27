# The vehicle, as IVX's parts see it

A plugin that has a branch of the vehicle's signals is connected to the KUKSA Databroker itself, reads the branch and is
the one that sets it (ivx-docs IVX-VEH-002 §2; ivx `manifests/addresses.yaml`, `vehicle`). Climate is the first
(the car's climate plugin, `ivx-plugin-hvac`). `link/` is the library for that. What no plugin has as its own, the car's place, its state and who sits
where, is the Vehicle Observer's (IVX-VEH §4.0), which is not built yet. Here are its messages and a stand-in for it.

`vehicle-standin` answers at the observer's address (ivx `manifests/addresses.yaml`) for tests and the emulator. It reads
no vehicle: each answer says `CAR_AREA_STAND_IN`, its log begins with that, and who shows the place says so too. **It is
never part of an image for a car.**

It says what the file named by `IVX_VEHICLE_STANDIN` says, read again each time; without it the car is in Oslo and nobody
knows whether it stands:

```
area 485 23         tenths of a degree: Paris. `area none`: nobody knows where the car is
seat front_seat taken
                    or empty; driver_seat and rear_seat as well. Another word, or no line: nobody knows
car parked          or ready, or driving. Anything else, or no such line: nobody knows
```

In the emulator the seats are not the file's when `IVX_VEHICLE_BROKER` has the address of the KUKSA Databroker: then
it is what the simulated vehicle publishes there, and the answer says `CAR_AREA_SIMULATED`. `link/` reads it, with the
rules of the design (s-e069938d): the paths of the table and no other (`Seats.h`), a value only when it was published while we
listened, for five seconds (a seat for three), none when the Databroker is away or hangs. A provider therefore publishes again and again.

Whoever is connected, the stand-in and each plugin with signals of its own, is told by its environment:

| Environment | |
|---|---|
| `IVX_VEHICLE_BROKER` | `host:port` |
| `IVX_VEHICLE_BROKER_CA`, `_NAME` | the certificate's file and the name in it; without a file it is in the clear, for tests |
| `IVX_VEHICLE_BROKER_TOKEN` | the file of the token, which reads its own paths and nothing else |
| `IVX_VEHICLE_BROKER_ACTUATE` | a plugin's: the file of the token that may `actuate` its settable paths and nothing else. Without it nothing may be set: an image for a real vehicle has none until its gate |
| `IVX_VEHICLE_KIND` | a plugin's: `vehicle` when what the Databroker has is a real one's. Anything else, or nothing: it is simulated, and the plugin says so |

What is asked for goes to whoever provides that path in the Databroker, and the answer says only whether it was handed on.
What came of it is what the provider then publishes.

CMake builds the stand-in's half with `-DIVX_VEHICLE_BROKER=ON` (gRPC, Protobuf). The car's state and its place are not read
of the Databroker yet: the observer of a real car (M1).

Who sits where is for Nina's core alone, presence and never who; no plugin may ask it (ivx `scripts/check_addresses.py`),
and it is in no log. Each unbroken stretch of taken has a number of its own, given by the observer because only it sees
every change.

The area is asked of it. Whether the car is parked it tells Theia's State Management, twice a second,
and whoever needs that reads it there (IVX-EXP §9): IVI Core does (`state/CarWatch.h`), for IVI Experience, and so does a plugin that needs it (the phone, for pairing): one judge of parked, never a reading of the plugin's own. `heard()` tells an answer that says nothing from no answer. When nobody knows it says nothing: after 3 s State
Management is back at `RUNNING`, which counts as driving. That message has no word for a stand-in; only the log has it.

`lib/` and `proto/` are made by `vehicle/generate` from ivx's `manifests/vehicle_observer.art`, with State Management's messages from Theia, and committed; the workflow
"Generated files" makes them again and compares.

`link/` is the library of a process that has a connection of its own to the Databroker (ivx-docs IVX-VEH-002 §2.1): the
connection and what is heard (`Broker.h`, `Readings.h`), for the table of paths that the process hands in, and its test kit
(`Databroker.h`: the Databroker itself, a provider, a vehicle that carries out). `Requests.h` follows
what was asked for until the vehicle reports it, or something else, or nothing. It knows no zone and no seat.

**What is refused as the car is** is refused here, for everybody who sets (`Conditions.h`): a door, the trunk, the hood and a lock
unless the car is parked, a window and the roof not opened while nobody knows how the car is. A plugin says in `Broker::To::car`
how it learns that: State Management, asked anew at each such setting; one that does not say it is refused always. The answer is
`Sent::NotNow`, and the Databroker has heard nothing. The table is nina-narratives' `ontology/fields/car-conditions.yaml`, which her rules
read too; `link/conditions.py NARRATIVES` makes `CarConditions.inc` of it, and "Generated files" compares. What the table says is never set
(the fuel and charging flaps) has no row here: nobody has the right to it (ivx `manifests/addresses.yaml`), and that is what keeps it.

### The simulator

`link:vehicle-simulator` is a simulated vehicle's climate behind the Databroker itself, for a test of a plugin as it is deployed
(`tests/node-plugin`, `databroker = True`). It is told by the same file as the stand-in, read ten times a second:

```
air driver - 21.5 40
                    a zone: measured, set, fan in percent; `-` for what the vehicle does not say. `air none`: nothing is.
                    `cabin` is measured, `driver`, `passenger` and `rear` have what is set, the driver has the one fan
takes Vehicle.PATH  asked for it, the simulated car writes it into LINES.carried and moves nothing: whoever writes LINES does
gateway refuses     how it takes what is asked for: there is no token to set with; `away`: nobody is there who carries it out;
                    `silent`: taken, and nothing follows. No such line: it is so 300 ms later
signal Vehicle.Diagnostics.DTCList list B1A00 C0101
                    any other signal of testdata/vss.json: `is true`, `number 1.5`, `whole 3`, `signed -3`,
                    `double 1.5`, `word LOW`, `list` and its words, `numbers 3.6 3.7`, or nothing: it is there and has no value
```

Theia's supervisor gives a process 1 GiB of addresses, and gRPC's threads reserve more than that on a machine with many
cores: `Broker` therefore limits malloc to two arenas, for the whole process.

### From another repository

A plugin in a repository of its own takes `vehicle/link` from here, and copies nothing.

- **Bazel.** Its `MODULE.bazel` has `ivx_hmi` and, because Bazel ignores the overrides of a dependency, the same
  `git_override` as ours for `ivx_toolchain`, `ivx` and `pero_theia`; and `register_toolchains("@ivx_toolchain//toolchain:all")`,
  or the machine's own compiler is taken. Our plugins it need not name. Then `@ivx_hmi//vehicle/link` (the connection) and
  `@ivx_hmi//vehicle/link:requests`; for tests and an application on the build machine `:databroker` (the Databroker and a
  simulated vehicle, `Databroker.h`), `:databroker_program` and `:testdata`.
- **CMake**, with the target's SDK: `add_subdirectory(<ivx-hmi>/vehicle/link vehicle_link)` and link `vehicle_link`.
- **A simulated vehicle repeats itself.** A value counts only when it is published again while the plugin listens, and for
  five seconds: one that is published once is never seen. An attribute (the car's brand, the driver's side) the Databroker
  tells only when it changes, however often it is published: its row says `fixed`, and what is held counts.
- **On Ubuntu 22.04**, gRPC 1.30 waits for ever on a socket file when two threads call (its `epollex`): run the tests there with
  `GRPC_POLL_STRATEGY=epoll1`.
