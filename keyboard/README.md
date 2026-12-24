# The on-screen keyboard's voice key

The keyboard itself is another program's: [OpenVirtualKeyboard](https://github.com/ivx-dev/OpenVirtualKeyboard) (MIT, ivx-dev's fork), Qt's
input method in the System UI's process, there when the image has it and `QT_IM_MODULE=openvirtualkeyboard` is said to `ivx-system-ui`.
[`system-ui/Keyboard`](../system-ui/Keyboard.h) tells it when it may come and how large it is.

Who hears for its voice key is Nina's core: her node `keyboard` (ivx's ledger: `nina-keyboard`) turns the hearing on and off for the field in
focus and tells what it understood. `KeyboardEar` is the end in the System UI's process (`ivi-core/node/Hearing.cc`). No page of a plugin has
this way in: only the System UI turns the hearing on.

`lib/` and `proto/` are made by `keyboard/generate` from ivx's `manifests/keyboard.art`, committed, and compared by the workflow "Generated files".

When she refuses, as with her microphone off, the voice key goes out, the keyboard's space bar says why for 3 s (`notice`), and the
System UI writes `voice key: …` to its journal. The key never opens a microphone that somebody switched off.
