# Navigation (plugin 20, `system.navigation`)

IVX-INF 4.1's navigation domain, the service alone: position, search, routing and guidance. Browsing, a preview and
guiding are apart: a preview never starts guidance; a new search makes the answers of the one before it stale; a fix
expires on its own, and with it expired guidance does not move on and no prompt is given; a reroute is a new route
revision and every prompt of the old one is gone; a prompt waits for the audio side's focus and is checked again when it
is asked for (`PromptNext`), given once; a remote display's cue expires on its own and local guidance does not need it.

NOT IN AN IMAGE, AND NOTHING DRAWS OR SAYS IT YET. Neither the car nor Nina Live has a map or directions; the map data
and its licence, the provider of routes and search, the position (the exact one needs IVX-VEH's exception for
navigation), what is drawn and what is said, destinations and history, and Nina's part are the owner's choices
(ivx-controller has them: ivx s-fd30baf8, steps/navigation-page.md).

Until then everything it uses is a stand-in in its own process, offline, and it opens no network:

- the position: `Fix`, a point with its expiry (`lasts_ms`, at most a minute), as a test or a stand-in gives it. It
  reads nothing of the Vehicle Observer;
- the search: five invented places, found by their names; the answer comes with `SearchDone`, as a provider's would,
  later, and is taken only for the current question;
- the router: along the first road to the destination's longitude, then along the second ("Northway", "Southway") to
  it, with a turn between; 50 km/h for the duration; data version "stand-in 1";
- the prompt: made 200 m before a manoeuvre, lasting 10 s.

| Written by hand | What |
|---|---|
| `system/navigation/package.art` | the model. After a change: `plugins/generate plugins/navigation` |
| `apps/NavigationPlugin/impl/` | the process and its stand-ins |
| `../../tests/navigation/` | its test: INF-T08, INF-T09, NV-01, NV-02 |

It has no view, so the general check of `tests/node-plugin` (which loads a view) is not for it.

```sh
scripts/bazel test --lockfile_mode=error //tests/navigation:navigation_test
```
