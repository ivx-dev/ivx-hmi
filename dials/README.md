# The car's two dials

Six moves, told on Theia to the System UI (ivx `manifests/dials.art`): each dial turned back or forward by a notch, or
pressed. They do not come through a window's keyboard, because the System UI's window and Nina's share the screen and a
dial works whichever was touched last. What a move is for is in [`system-ui/Dials.h`](../system-ui/Dials.h).

The System UI's process has the port (`ivi-core/node`). A car's two dials are boards on USB: [`usb/`](usb/README.md) reads them,
[`firmware/`](firmware/README.md) is what runs on them, [`PROTOCOL.md`](PROTOCOL.md) is what they say to each other. None of it has been
tried with a board yet. In the emulator `dials-standin` takes the reader's place, **never in an image for a car**:

| | turned back | pressed | turned forward |
|---|---|---|---|
| Left | F1 | F2 | F3 |
| Right | F5 | F6 | F7 |

And two fingers, for who has only a mouse: F8 and F9 make a touch screen of its own (`IVX_DIALS_STANDIN_FINGERS`, which the emulator's image sets to
`/dev/uinput`) say that two fingers go sideways on the
left pane, one size smaller or larger. **Ctrl held and the mouse dragged with its left button** is two fingers that go where the mouse goes, the
second a little below the first or above it ([`Drag.hh`](Drag.hh)); as long as Ctrl is held nobody else gets the mouse, and a click with it is
nothing. That is no move of a dial: it goes to the compositor as any finger does. Without the right to
`/dev/uinput` all of this is for nothing, and it says so.

It reads every keyboard in the folder `IVX_DIALS_STANDIN_FROM` (in the emulator's image `/dev/input`), one plugged in later too, and needs
the right to: the group `input`. It takes the keys from nobody: a window that has the keyboard gets them as well. With
Ctrl, Shift, Alt or Meta they are not the dials'. It sees all that is typed, and neither logs nor keeps any of it. When no
System UI is there, a move is for nothing: none is sent later.

**Without the two names it opens no device, and a test never names one of this machine's.** A touch screen made on a desk is a
touch screen of that desk: on 24 December 2026 the test below had made one there at each run.

CMake builds the stand-in with `-DIVX_DIALS_STANDIN=ON`. `lib/` and `proto/` are made by `dials/generate`, committed, and compared by
the workflow "Generated files".
