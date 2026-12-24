# Notices (plugin 19, `system.notices`)

What a trusted producer publishes for the people in the car (IVX-INF 4.6): kept until it is dismissed, withdrawn or
expires; given to the presenter (L8) only while it is valid, checked again when it asks; dismissed once. A ring's
dismissal is the notice's alone: nothing here acts on a notice's actions, they are references, each its owner's to check.
A notice can be shown (its title) or said by Nina as one of her spoken notes (its words, its level, withdrawn by its key:
Nina Live's way).

NOT IN AN IMAGE, AND NOTHING SHOWS OR SAYS IT YET. Neither the car nor Nina Live has a list of notices, so there is no
screen to port; how a notice is shown or said, who may publish, what may come while driving, phone notices, limits and
what Nina is told are the owner's choices (ivx-controller has them: ivx s-fd30baf8, steps/notices-page.md). Until then
this is the service alone, with its model and its test.

| Written by hand | What |
|---|---|
| `system/notices/package.art` | the model: a notice, the state, six operations, one node. After a change: `plugins/generate plugins/notices` |
| `apps/NoticesPlugin/impl/` | the process |
| `../../tests/notices/` | its test, INF-T15 and NO-01..04 |

- Expiry: `lasts_ms` from when it is published, at most a day, by this process's clock. What has expired is removed
  before anything is read, presented or dismissed, and by a timer at the next expiry.
- Deduplication: a producer's newer notice of one key, or of one id, replaces the older. Another producer's id is refused.
- Profiles: only the current profile's notices are listed, presented or dismissed. A private one goes when its profile
  is left; another profile's stays, unseen. Who chooses the profile is not decided: `Profile` is for its stand-in and
  the tests.
- At most 32 held, of all profiles; the state lists eight, the most urgent first, and of two as urgent the older.
- Not yet: the producer as the transport says it (the design's "trusted producer": now it is what the notice says),
  the broadcast seen by a listener (the test runs without a supervisor, so nobody watches), Nina.

It has no view, so the general check of `tests/node-plugin` (which loads a view) is not for it, and `plugins/generate`
makes its process alone.

```sh
scripts/bazel test --lockfile_mode=error //tests/notices:notices_test
```
