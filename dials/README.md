# The car's two dials

Six moves, told on Theia to the System UI (ivx `manifests/dials.art`): each dial turned back or forward by a notch, or
pressed. They do not come through a window's keyboard, because the System UI's window and Nina's share the screen and a
dial works whichever was touched last. What a move is for is in [`system-ui/Dials.h`](../system-ui/Dials.h).

The System UI's process has the port (`ivi-core/node`). What reads a car's encoders is not built. In the emulator
`dials-standin` takes its place, **never in an image for a car**:

| | turned back | pressed | turned forward |
|---|---|---|---|
| Left | F1 | F2 | F3 |
| Right | F5 | F6 | F7 |

And two fingers, for who has only a mouse: F8 and F9 make a touch screen of its own (`/dev/uinput`) say that two fingers go sideways on the
left pane, one size smaller or larger. **Ctrl held and the mouse dragged with its left button** is two fingers that go where the mouse goes, the
second a little below the first or above it ([`Drag.hh`](Drag.hh)); as long as Ctrl is held nobody else gets the mouse, and a click with it is
nothing. That is no move of a dial: it goes to the compositor as any finger does. Without the right to
`/dev/uinput` all of this is for nothing, and it says so.

It reads every keyboard in `/dev/input` (or in the folder `IVX_DIALS_STANDIN_FROM`), one plugged in later too, and needs
the right to: the group `input`. It takes the keys from nobody: a window that has the keyboard gets them as well. With
Ctrl, Shift, Alt or Meta they are not the dials'. It sees all that is typed, and neither logs nor keeps any of it. When no
System UI is there, a move is for nothing: none is sent later.

CMake builds it with `-DIVX_DIALS_STANDIN=ON`. `lib/` and `proto/` are made by `dials/generate`, committed, and compared by
the workflow "Generated files".
