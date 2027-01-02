# A cabin sensor: is somebody at this place?

A prototype. A radar looks at the cabin, and for each place it is said: empty, somebody, or not known. The board of today
is TI's AWR1843BOOST (77 GHz) with the out-of-box demo of mmWave SDK 3.x, and something smaller will replace it, so
whoever asks sees [`People.h`](People.h) and nothing of the radar.

**No board has been tried yet.** What follows is tested against made-up frames. Every number marked GUESS in
[`config/cabin.cfg`](config/cabin.cfg), and every number in [`config/places.conf`](config/places.conf), is one.

## What it says

`CabinSensor::people(now)`, to be asked again and again, gives whether the sensor is well and for each place:

| | |
|---|---|
| `number` | a number of ours, from the file of places; nothing of the vehicle's |
| `seen` | `Empty`, `Somebody` or `NotKnown` |
| `sure` | when the sensor last had grounds for `Empty` or `Somebody`; none if it never had |
| `moves` | whether something moves there, a person or not; none while the sensor is not well |

- **Somebody** after sights that follow each other for `come` seconds. A single sight is nobody.
- **Who sits still is not gone.** The radar sees a person who holds still only now and then. Each such sight renews
  `sure`; without one the place stays `Somebody` for `gone` seconds (60), and `sure` tells how old that is.
- **Empty** after `empty` seconds (20) without a sight, where nobody was known to be.
- **Not known** at the start, and whenever no whole new frame has come for `silent` seconds: the port is gone, the board
  hangs, every frame is broken. Never `Empty`. Afterwards the time of silence counts for nothing, and a place where
  somebody was last still has the longer time to go.

What it does not say: who it is, how many, a child or an adult, heart rate, breathing. This board with this demo does not
give the last two, and nothing here pretends to.

**`Empty` means "nothing seen", not "nobody there".** A sleeping child under a blanket may give no point for minutes, and
whoever sat motionless before the sensor started may be called `Empty`. Nothing on which a person's safety hangs may
be decided by it.

## What leaves it

The states per place, as `line()` in `People.h` writes them:

```
well=yes 1=somebody,sure=0.2s,moves=yes 2=empty,sure=0.0s,moves=no
```

No points, no distances, no count of them, in no log and no file. With `--frames` the reader also says how many frames
came and how many were broken: that is about the port.

## For whoever connects it to the vehicle

Not connected, on purpose. `Vehicle.Cabin.Seat.*.IsOccupied` is a yes or a no, and there are three states here:

| State | `IsOccupied` | Because |
|---|---|---|
| `Somebody` | `true` | also while it is only held; a reader who needs to know how fresh it is needs `sure`, which the signal cannot carry |
| `Empty` | `false` | only from a well sensor, and only for comfort (heating, air, a greeting), see above |
| `NotKnown` | **not written**; what was written is withdrawn, or marked as not available | `false` would say "nobody sits there", which nobody knows. Leaving the old value would be as wrong: it looks fresh |
| sensor not well | as `NotKnown`, for every seat | |
| `moves` | nothing | the signal says who sits, not what moves |

- Which place number is which seat is the table of the one who connects it, not of this folder.
- If the seat has a switch of its own, the switch decides; the radar may add a `true`, never a `false`.
- One writer per signal.

## The parts

| | |
|---|---|
| `People.h` | the interface, and its line |
| `Frame.h` | the demo's frames from the bytes of the port: cut, joined, broken, lying |
| `Settings.h`, `config/places.conf` | the boxes of the places in metres, and the times |
| `Radar.h` | from points to states |
| `Port.h` | the two serial ports, and the sending of `config/cabin.cfg` |
| `reader.cpp` | `cabin-sensor-read`: a port in, lines out |
| `player.cpp` | `cabin-sensor-player`: a board that is not there |

Written from the layout that TI's public headers and the mmWave SDK user guide (3.6) describe. No file and no code of TI's
is here.

## Without a board

```sh
scripts/bazel build //cabin-sensor:all
mkdir -p /tmp/board
bazel-bin/cabin-sensor/cabin-sensor-player --places cabin-sensor/config/places.conf --dir /tmp/board &
bazel-bin/cabin-sensor/cabin-sensor-read --places cabin-sensor/config/places.conf \
    --data /tmp/board/data --commands /tmp/board/commands --config cabin-sensor/config/cabin.cfg
```

With scenes of your own: `person:1:10 still:1:120 silent:5 broken:5 empty:90`.

Tests: `scripts/bazel test //cabin-sensor:all`. The fuzz run there is without sanitizers, which the pinned GCC does not have;
`cabin-sensor/fuzz-sanitizers.sh` runs it with them under the host's clang, and GitHub runs that nightly and when this folder
changes (.github/workflows/fuzz.yml).

## With the board: what can only be seen there

Until step 6, keep the cabin (or the room in front of the board) empty.

1. **The demo on the board.** Power off; jumpers SOP0 and SOP2 on, SOP1 off; power on. With TI's UniFlash write the SDK's
   `xwr18xx_mmw_demo.bin` (or the radar toolbox's prebuilt out-of-box demo for the 1843 BOOST) as Meta Image 1, through the
   command port. Power off, SOP2 off and SOP0 left on, power on. The board needs its own 5 V supply besides the USB cable.
2. **Which port is which.** USB at the socket of the XDS110. `ls -l /dev/serial/by-id/` shows two lines with `XDS110`:
   `if00` ("Application/User UART") should be the commands, at 115200, and `if03` ("Auxiliary Data Port") the data, at
   921600; mostly `ttyACM0` and `ttyACM1`. To be sure: in a terminal program at 115200, Enter at the command port gives
   `mmwDemo:/>`; the data port gives nothing. No right to open them: the user has to be in the group `dialout`.
3. **The configuration.** Close the terminal program, then
   ```sh
   bazel-bin/cabin-sensor/cabin-sensor-read --places cabin-sensor/config/places.conf --frames \
       --commands /dev/ttyACM0 --config cabin-sensor/config/cabin.cfg --data /dev/ttyACM1
   ```
   Expected: no "not configured"; the first line `well=no`, and within some seconds `well=yes`. If a command is refused it is
   named: correct the line, and if it was `channelCfg`, `adcCfg` or `lowPower`, switch the board off and on first. If
   `sensorStart` is, the guess in `profileCfg` or `frameCfg` is the first suspect.
4. **The pace.** `frames=` grows by 25 every 5 seconds, and `broken=` stays at 0 or 1. Fewer: the demo is too slow for its
   frame. Many broken: the wrong baud rate, or the other port.
5. **Empty is empty.** With nobody there, all places `empty` after 20 seconds, and so for ten minutes. If not: raise `snr_db`
   or `points`, or the two thresholds of `cfarCfg`.
6. **The axes.** One person at a place, moving an arm: that place and no other says `somebody` within about two seconds. The
   place on the other side does: left and right are swapped (x is to the sensor's *own* right). One behind: y. None: z, or
   the field of view in `aoaFovCfg`; the antennas see about 15 degrees up and down well, so how the board is tilted counts.
7. **Who sits still.** One person, still, for ten minutes, with `--every 5`. Must stay `somebody`; the oldest `sure=` in the
   run is the number to set `gone` by (three times it). If it grows beyond a minute, try `clutterRemoval -1 0`: then seats
   give points too, and step 5 has to be done again.
8. **Who was there first.** The person sits still before the reader starts. `empty` is the weakness to measure here.
9. **Each place**, alone and with its neighbours taken: whether a person in front hides one behind, and whether an arm
   across makes two.
10. **The plug.** USB out while it runs: `well=no` and every place `not-known` within about a second. In again: it configures
    the board by itself (if the ports come back under the same names; the names under `/dev/serial/by-id/` do). Then the
    board's power alone off and on, the USB left in: after 10 seconds of silence it configures the board anew.
11. **Started anew**: the reader stopped and started while the sensor runs. The configuration is taken again.

For a picture of the points while setting up, TI's own mmWave Demo Visualizer; here there is none, on purpose.
