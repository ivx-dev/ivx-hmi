# google

The person's Google account in the car (id 27, IVX-HMI §19.2): whether its sign-in works, and the calendar and the open tasks read with
it. Ported from Nina Live's Google plugin, in C++, as a process of its own. It is for demonstrations, only reads, and keeps nothing.

**The sign-in is Nina's.** Her setup writes `google-token.json` into her own configuration, and the services that the person chose beside it, in
`google-token-services.json`. Only her user may read them, so this process runs as her user, from a systemd unit of its own
(`ivx-google.service`) and not from Theia's supervisor. A file that is written, changed or removed is noticed within a second.
Nothing of it is in a message, a log or an error: those have the end that was asked, its status and one word of Google's.

| Written by hand | What |
|---|---|
| `account/` | plain C++: the sign-in read, what is asked and when, what Google says. No Theia, no network |
| `system/google/package.art` | the model: `Now`, `Events`, `Tasks` and `Again` |
| `apps/GooglePlugin/impl/` | the process: files, network, messages |
| `apps/GoogleView/impl/`, `web/` | the page: whether it works. The calendar and the tasks themselves are Agenda's to show |

- Each service is read every five minutes; after a failure first after 15 seconds, then twice as long each time. What was read stays while
  there is no network, and goes with the sign-in.
- A sign-in that Google does not take any more (`invalid_grant`) is not tried again by itself.
- Calls count on the person's own project (`quota_project`); where it may not carry one, that call is made once more without it.

Not here yet: signing in on the car's screen, and the keys. Nina's Agenda still reads the calendar by herself, not from here.

```sh
scripts/bazel test --lockfile_mode=error @google//account/... //tests/node-plugin:google_test //tests/node-plugin:google_own_test
```
`IVX_GOOGLE_FROM=http://127.0.0.1:PORT` puts a test's own server in Google's place, and the log says so.
