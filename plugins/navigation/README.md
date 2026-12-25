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

Behind `IVX_NAVIGATION` (off, and ON is refused): built and tested with Bazel only.

Until then everything it uses is a stand-in in its own process, offline, and it opens no network:

- the position: `Fix`, a point with its expiry (`lasts_ms`, at most a minute), as a test or a stand-in gives it. It
  reads nothing of the Vehicle Observer;
- the search: five invented places, found by their names; the answer comes with `SearchDone`, as a provider's would,
  later, and is taken only for the current question;
- the router: along the first road to the destination's longitude, then along the second ("Northway", "Southway") to
  it, with a turn between; 50 km/h for the duration; data version "stand-in 1";
- the prompt: made 200 m before a manoeuvre, lasting 10 s.

## The owner's six choices: the defaults taken until he answers (his to change)

Where the service needs an answer it takes the one of the page of choices' "what I do now" (ivx s-fd30baf8,
`steps/navigation-page.md`), and nothing here is built for only one of his possible answers:

| His choice | The default here |
|---|---|
| 1. map data and its licence | none: no map, nothing drawn |
| 2. the provider of routes and search | on the device, offline: the stand-ins below; nothing leaves the car |
| 3. the position | a stand-in fix as a test gives it; the exact position (IVX-VEH's exception) is not read |
| 4. what is drawn and what is said | neither: the state and the prompt are given to whoever asks, nobody asks yet |
| 5. destinations and history | none kept: a route lives while it is guided, nothing is written |
| 6. Nina's part | none: no tool of hers, no words for her model |

## Coverage and limits (VAL-IT33: "record available route coverage and provider limitations")

The test records them from the service's own answers (`RECORD VAL-IT33` in its output): five invented places,
59.9050-59.9400 N, 10.7300-10.7700 E, data version "stand-in 1". Its limits: the places are invented and only those
are found; a route is two straight legs, whatever the roads; the duration is at 50 km/h; no traffic; no map; offline
only. A real provider replaces all of it, and its coverage is recorded the same way.

A lost fix: no progress, no prompt, and no remote cue (a cue of a place it does not know it is at); with the fix back,
guidance goes on, and a prompt lost to the fix alone is made again while its manoeuvre is still ahead. A prompt that
waited for the focus past its time is gone for good (AUD-T20).

| Written by hand | What |
|---|---|
| `system/navigation/package.art` | the model. After a change: `plugins/generate plugins/navigation` |
| `apps/NavigationPlugin/impl/` | the process and its stand-ins |
| `../../tests/navigation/` | its test: INF-T08, INF-T09, VAL-IT33, NV-01, NV-02, NV-03 |

It has no view, so the general check of `tests/node-plugin` (which loads a view) is not for it.

```sh
scripts/bazel test --lockfile_mode=error //tests/navigation:navigation_test
```
