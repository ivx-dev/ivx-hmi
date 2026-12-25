# The active profile (plugin 22, `system.profile`)

Whose settings are in use in the car (IVX-INF 4.6, IVX-SEC 4.1). One node holds the active profile and an epoch that
only grows; every plugin that keeps something of a profile is told each switch, and acts for a profile only as told:
never for one that a request names (SEC-T02, "profile strings are not credentials", IVX-SEC :81).

THE RULING (the owner, 24 December 2026: "ONE ACCOUNT IN THE CAR ... multi-account is future work, we will not do it";
ivx-controller from it, ivx s-fd30baf8, steps/profile-page.md): one profile, the account's; every start takes it; a
switch is an operation only, for the tests and a later login, offered to nobody; a member's or a guest's turn changes
nothing of whose settings are in use; the seat is never read (IVX-SEC :79). NOT IN AN IMAGE, NO VIEW, behind
`IVX_PROFILES` (off).

| Written by hand | What |
|---|---|
| `system/profile/package.art` | ivx's `manifests/profile.art`, byte for byte (its `check_addresses.py`). After a change there: `plugins/generate plugins/common`, then `plugins/generate plugins/profile` |
| `apps/ProfilePlugin/impl/` | the process |
| `../../tests/profile/` | its test, PR-01..04 and SEC-T02's half |

- The account's profile is `default`, as every plugin had it before.
- `Now` reads; `Switch(profile, expected_epoch)` changes, only from the epoch the caller saw. A name that is no folder's
  (small letters, digits, `-` and `_`, 31 at most) is `PLUGIN_INVALID`; another epoch `PLUGIN_REFUSED`; the same profile
  `PLUGIN_OK` and nothing changes. The answer's `active` is what stands, also after a no.
- The epoch: one more at each start and each switch, written in the folder `state` (whole or not at all) BEFORE it is
  told; when it cannot be written nothing changes and the switch is refused. So a plugin never sees one epoch twice, and
  an answer that was asked for an older one changes nothing (IVX-SEC 4.1: admission closes first, and the plugin
  invalidates what was asked before).
- Told on `events` at each switch and to each new listener.

THE SWITCH IS NO GUARD: `ProfileSwitching` is an interface of its own, so that a plugin that reads is not handed it,
and no plugin's model requires it. But any process on the car's TIPC can still call it, and the node cannot know who
does. What a login will be is open (IVX-SEC :79).

It has no view, so the general check of `tests/node-plugin` (which loads a view) is not for it, and `plugins/generate`
makes its process alone.

```sh
scripts/bazel test --lockfile_mode=error //tests/profile:profile_test
```
