# The release gate's cases that run on a host

The cases are IVX-VAL's (ivx-docs, `design/IVX-VAL`). They need a fault put inside a service or an order of events that
a seed gives, so no guest can run them. Each is shown here on a host (V1) and no higher. The tests carry the case's id
in a comment, except those of `@ivx`, which live in the ivx repository.

`//...` runs every target below but `@ivx//sitl/native:stack_test`, which is run by its name:

    scripts/bazel test //experience:attention_test @ivx//sitl/native:stack_test

| Case | Test targets | What it shows | What it does not show |
|---|---|---|---|
| VAL-IT27 equal claims | `//experience:attention_test` | Three sources of one rank say, repeat, end and start anew in an order a seed gives. At each tick the winner is the one of IVX-EXP 5.1. The same cuts give the same winners. A recorded cut gives its choice again. A source holds 8 claims at most. What ended or started anew is not applied | That any of this runs in the car: `Attention` is linked into no image. No screen, no dial |
| VAL-IT28 wrong peer, bad message, clock, revision, duplicate | `//tests/audiod:audio_port_test`, `//tests/dial:gate_test`, `@ivx//sitl/native:stack_test`, `//tests/feature:feature_test` | The sound service refuses a caller that its unit does not name, and closes on a packet that is no JSON object. The radio stand-in refuses a passed deadline, a deadline past the grant, an old revision, a wrong scope and changed content; nothing is dispatched. An identical retry is done once. A request made from a fresh snapshot is done. A sample from the future or past its time is not shown | Peer checks on a car's IPC: the radio stand-in trusts its one caller. Broken bytes on the Theia wire |
| VAL-IT32 answer lost, slots full, evicted id | `//tests/dial:gate_test`, `@ivx//sitl/native:stack_test` | With no effect seen, a request ends UNCONFIRMED at its deadline. With all 16 records open the next is BUSY. A retry gets the closed answer. An id that was refused and then forgotten is STALE. Nothing is done twice | A real service: this is the stand-in of ivx `sitl/native`. It never frees a record, so after 16 it stays BUSY |
| VAL-IT04 acknowledged, state unchanged | `//tests/dial:dial_test` (control `:shortcut_test`), `//tests/system-ui:audio_ui_test` | The station asked for is never shown. At the deadline the panel shows "Unavailable" and the request is not sent again. The volume shown is the confirmed one | No words say "not confirmed", and nothing marks the wait. A confirmation that never comes is not run at the volume's view. No real radio or sound card |
| VAL-IT31 its revisions | `//tests/feature:feature_test` | A state of an older revision than the one shown is refused (one revision back; 41 after 43 is the same guard) | The rest of the case: FM restored after Nina is lost, and the two turns (ivx S02) |
| VAL-IT34 failed write in a switch, expired notice | `//plugins/common:profile_settings_test`, `//tests/profile:profile_test`, `//tests/fm_radio:fm_radio_test`, `//tests/notices:notices_test` | A settings write that fails, also one cut in its middle, leaves the profile's file and values whole. A switch whose own write fails is no switch. An old request after a switch changes nothing. An expired notice is not shown or dismissed | Several plugins switching as one: each is told by itself. A power cut. Profiles are in no image. As root, two of the failed writes are NOT_RUN |
