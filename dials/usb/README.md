# The dials on USB

`dials-usb` reads the car's two dials, two boards with a turning ring, a push and a round screen ([`../firmware`](../firmware/README.md)), by
the lines of [`../PROTOCOL.md`](../PROTOCOL.md), and tells their moves to the System UI as [`../README.md`](../README.md) has them. It has the
stand-in's place and its address: of the two only one can run.

| It is told | |
|---|---|
| `IVX_DIALS_USB_FROM` | the folder of the dials' ports: `/dev/ivx-dials`, which the udev rule makes |
| `IVX_DIALS_USB_KEPT` | the file that says which one is left, for instance `/var/lib/ivx/dials`. Its folder must be there, and be its to write. |

Without both it opens nothing. It needs no root: [`70-ivx-dials.rules`](70-ivx-dials.rules) goes to `/usr/lib/udev/rules.d/` (on a desk `/etc/udev/rules.d/`,
then `udevadm control --reload` and `udevadm trigger`), and the user that runs it is in the group `dialout`.

CMake builds it with `-DIVX_DIALS_USB=ON` and installs the rule too.

## Which one is left

By the name in a dial's hello, never by the order or the place of plugging. The file has two lines, `left NAME` and
`right NAME`. Two dials that are not both in it are asked about: **the first press of the left one** settles it. Until then no move is told. A turn settles
nothing, nor does a press within half a second of the question. The press that answers is no move.

- To be asked anew: end `dials-usb`, delete the file, start it.
- One of the two is missing: the other one works, if the file has it.
- A dial is exchanged: with the new one it is asked again.
- Two say the same name: neither is used, and the log says so. With our firmware this does not happen.
- A third one is for nothing.

### What a person is told

`Reader::asks()` says it, `DialsThere` of ivx's `manifests/dials.art` brings it to the System UI once a second and at each change, and that has a line for
it at the lower edge of the middle ([`DialsNotice.qml`](../../system-ui/qml/DialsNotice.qml)), which a tap puts away:

| `asks()` | On the car's screen |
|---|---|
| `PressLeft` | "Press the left dial." until it is pressed; then "Thank you. Left and right are known now." for four seconds |
| `OtherDial` | "One dial is not known. Connect both." |
| `OneName` | "The dials have the same name. Neither works.", for a workshop |
| `Nothing` | nothing |

The dials say it on their own screens as well (`Press the left dial`, `Connect the other dial`, `Two with one name`), in English.

## What a settled dial shows

What the System UI says (`DialsShown`): what a turn is for, the value in words with its unit, an arc where it has a least and a most, muted colours when
a turn is for nothing, day or night, and dark while the car's screen shows nothing. Three seconds without it, and the dial shows `Left` or
`Right`, by night.

## What is open

- Not tried with a board ([what to try](../firmware/README.md#to-try-with-the-boards)).

`reader_test` has the cases over ptys with the firmware's own logic at the other end; `usb_test` runs the program and Theia too.
