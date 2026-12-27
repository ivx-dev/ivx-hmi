# The screen, by Nina's word

"Show me the film", "put the radio on the left", "bigger", "fold it away". Nina's tools for what a person does with a finger: a
tap on a tab, the fold sign, two fingers on the left pane. It has no card, no tab and no process.

| | |
|---|---|
| `system/screen/package.art` | the model: `screen_now`, `screen_show {app}`, `screen_fold`, `screen_size {larger}` |
| `nina/` | her tools, what she must know, and her rules. The three deeds are verbs of the plugin's own (`own` in her ontology): easily taken back, and nothing that she weighs. Showing a film is not playing it, so they are no `viewing` |
| `lib/`, `proto/`, `config/` | made by `./generate` after a change of the model |
| `../../ivi-core/node/CoreNode.cc` | the node, in the System UI's process, at the plugin's address. It is served only while this folder is installed (`served_by: ivi-core` in `plugin.yaml`) |
| `../../system-ui/ScreenByWord.h` | who carries it out, over the same signals as a finger: the pane's rules decide |

She is answered when it is so on the screen, or after 1.2 s that it did not come to it (`SCREEN_NOT_SEEN`). A film is not shown
while the car is not known to be parked (`SCREEN_ONLY_PARKED`), and it does not come up later by itself. Nothing is started: to
play a film stays the button on it.

She turns the screen to what she attends to (ivx-docs IVX-HMI-BAR §2): a view's word (calendar, todo, notes, timers,
seats, doors, charging) opens that view directly, as its button does; her prompt says when. `//plugins:screen_views_test`
checks that every view a manifest declares is a word her prompt and tool name.

After a change of `nina/`: `plugins/build-rules screen`, `scripts/nina-check screen`, `scripts/with-nina screen` (her side, with
the real Nina), and `//tests/plugin:pane_ui_test` (the shell's).

Not in an image yet: CMake's `IVX_SCREEN` is off. Not tried: a guest, her real model, her voice.
