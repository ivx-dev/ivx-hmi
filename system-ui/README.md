# IVX System UI (L7), host SITL

The persistent Qt Quick System UI, per
[System UI Engineering Prototype v0.1](https://github.com/ivx-dev/ivx-docs/blob/main/design/IVX-HMI/IVX_System_UI_Engineering_Prototype_v0.1.md).
It runs at 1280×400.

| Part | Role |
|---|---|
| [`FeatureModel`](FeatureModel.h) | Core's registry as a QML list model, with a revision. It updates in place while the set of features is unchanged. |
| [`LayoutManager`](LayoutManager.h) | Requests the fixture geometry and measures the attached Qt scene for feedback. Expanded: main area 960 wide, Nina 320, tabs 62. Minimized: main area 1280. The left pane takes half of that (480, or 640). |
| [`PresentationHost`](PresentationHost.h) | L7's side of the L8 boundary. It turns gestures into intents and executes L8's decisions (Core readiness, then QML attachment and layout). It acknowledges each result with the decision ID. It decides nothing itself. |
| [`qml/`](qml) | The window as a port of Nina Live's page (nina-kiosk `ha-ui/www/nina/side.html`): the tabs (Home, which stays in its place, one per plugin, Settings as the last, the time, her orb while she is small), Home as a column that scrolls ([`HomeColumn.h`](HomeColumn.h)), the settings (the Plugins card, where the supervisor's word on a plugin's process comes first: stopped, how often it failed, too much memory, Start again; then one card per plugin that declares `settings:`; Core keeps one panel of a plugin, so its card comes back with Home), and Nina's panel. `Theme.px` is the one scale. No volume, mute or microphone: the owner's order. Nina's panel is a labelled placeholder until Nina's native Qt view (nina-controller's `qt/` in nina-kiosk) is adapted to it. |
| [`Shell.h`](Shell.h) | The process wiring: Core, L8, the L7 parts, and the QML engine. |

A feature joins the System UI through the `ui` block of its manifest. See the
`ui` and `card` attributes of `ivx_feature` and
[Radio's `ui.json`](../features/radio/ui.json). The block gives:
- the name, icon and order;
- whether the feature appears in the launcher;
- its presentations, each with a kind: `full` (Panel.qml) or `card`
  (Card.qml, on Home as high as its `implicitHeight`; the order and which share a row: `HomeColumn.h`);
- a plugin's menu (`menu`, `menu_of`: ivx-docs IVX-HMI-VIEW §4; `views`, `default_view` and `view_of` of before are read as
  one), a tree whose nodes, depth first, are its `views`, each with its path, the node it is under, whether it has a page and
  whether nodes are under it. Its launcher, pressed, widens to the right into an ellipse with the first level's nodes; a node with
  nodes under it (marked) opens its page and shows them, the levels passed before them as breadcrumbs, each a way back; a node
  without nodes keeps its level. A node without a page opens the first below it with one. The plugin's own button goes back to the
  root, and at the root changes nothing: while its page is up its button is lit and its menu open. One menu is open at a time; while it is, the other launchers show their
  icons alone. What is open is marked, and the row keeps the mark in sight, clear of the fades at its edges, whoever opened the page and
  however little room there is; a person who moves the row by hand is left there until the page or the layout changes. A plugin without a
  place in the bar marks nothing of its own: its page is marked as the node that it is. A button selects the full presentation with the node's path, which the page is told as `model.view` (`ivx.view`), as
  the room. Nina's word for the screen (`ScreenByWord`) finds a node by its own name too ("the week", "seats") and opens it as
  presses would, the menu along its path. `configure` names the node that the plugin's own settings are on: the settings page has a
  button for it, and while that page is up the bar's Settings is an arrow back to the plugin's settings. A plugin without a button in
  the bar may have such a menu too: it is reached there, and nothing of it is in the bar.

Core embeds this block in the plugin metadata, so discovery checks it along
with the rest of the feature's identity.

```sh
scripts/bazel build //system-ui:ivx-system-ui
# Run with the generated Radio feature (on the machine that built it):
bazel-bin/system-ui/ivx-system-ui --sitl \
  $PWD/bazel-bin/features/radio/libradio-app.so \
  $PWD/bazel-bin/features/radio/radio-backend \
  $PWD/bazel-bin/features/radio/scaffold/manifest.json
```

`--sitl` sends each radio-provider feature a fixed sample through the stub
backend. This is a labelled provider fixture, not a service.

## Applying a decision

The host checks the session, pending decision, feature generation and lifecycle
before and after Core operations that can run QML. A reentrant selection keeps
its own queued execution. A superseded panel stays detached or is removed from
the slot, and eligible Home cards are restored. The launcher highlights only
the last valid, confirmed selection. During invalidation it shows no selection
until the host confirms Home or another target.

For feedback the host checks the visible slot, attached panel and descriptor
identity. It measures the top bar, application region and persona from the Qt
scene after layout, assigning a revision to the observed geometry. These
measurements provide host evidence only. AGL surface and focus confirmation
remain open.

## Day and night

The colours are `qml/Theme.qml`'s, two Solarized palettes behind named roles (ivx-docs IVX-HMI-DAY v0.1); no other QML file of the
System UI writes a colour (`//tests/theme:theme_test`). One property, `Appearance::mode` (`Appearance.h`), chooses: the Theme follows it
(a fade of 0.6 s, none with reduced motion), and IVI Core carries it to every plugin's catalog and page (`Registry::setMode`). It is
made of two words from outside, by two slots that are also the tests' hook:

- `choose(auto|light|dark)`: the person's setting. The settings card (plugins/settings/web/system.js) asks Nina,
  `/api/appearance {do: "state"}` → `{choice}` and `{do: "set", choice}` → `{done: true, choice}` or `{done: false, reason}`; she keeps
  it in the one profile. She tells the System UI over her component's contract, version 4: `look auto|light|dark`.
- `sense(DAY|NIGHT)`: VSS `Vehicle.Cabin.Infotainment.HMI.DayNightMode`, from a provider of the sun's position (not in this
  repository), with its hysteresis about sunrise and sunset and no change in a tunnel. The System UI has no Databroker client: Nina
  relays it, by her vehicle link, over the same contract: `daynight day|night`. Until her view says these lines, the System UI
  stays on Auto, dark.

Light and Dark hold against DayNightMode until Auto is chosen again; Auto follows it, and is dark until it is heard. Nothing is kept
across a restart of the System UI: Nina tells it again.

## Nina: the persona component

Nina is mandatory and is started with L8 when the System UI starts. Core does
not discover her. She runs as a separate process with her own window, so she
can be updated (Mender) and restarted independently of the System UI, and the
System UI places that window over its persona region (320×400, hers from edge to edge, at (960,0) when expanded). The contract is `ivx.persona/1`; its text
is in [`PersonaComponent.h`](PersonaComponent.h). In short:
- **Manifest:** exactly id, kind `persona`, contract, `"mandatory": true`, a
  non-empty version, appId, exec (all strings) and an optional env object.
  A refused manifest leaves the component in the state `invalid`: the System UI
  runs on, her region says "Nina is unavailable", and persona decisions are
  acknowledged on the layout alone. That is distinct from running without
  `--persona`, which only the System UI tests do.
- **Messages:** `ready <appId>`, then `place <rev> x y w h visible`, answered by
  `applied <rev> x y w h visible` from her window.
- **Contract 2**, after our `speaks 2`: `state asleep|awake|hearing|speaking|away`, shown by her orb among the tabs while she is
  small (grey asleep or away, which it also says; a ring while she hears, breathing while she speaks), and `ask home`, `ask small`, `ask settings`, `ask hear` from the buttons on her picture and a tap on it: requests to L8
  with the origin `persona`. Until her view has those buttons nothing on the screen makes her small.
- **Contract 3**, after our `speaks 3`: `step left`, `step right`, two fingers over her window (see the swipe below).
- **Contract 4**, after our `speaks 4`: `look auto|light|dark`, the person's appearance, and `daynight day|night`, the car's
  DayNightMode, given to `Appearance::choose` and `Appearance::sense(DAY|NIGHT)` (see "Day and night" above). Another word, another
  case, more words or one of these lines before our `speaks 4` is a protocol failure, as any unexpected line is.

We say `speaks 2`, `speaks 3` and `speaks 4` together, right after her ready line; a component of a lower contract ignores the newer
lines and never says theirs.

The manifest's `exec` is an absolute path, and the manifest may set `NINA_*`
variables only. Her process does not inherit the System UI's environment, only
the session and display variables and `NINA_*` (her token comes that way, from
L8's environment). So no library, plugin or QML path of the System UI can load
another Qt into her process. A component that needs its own library path ships
its own launcher (the tests' `ivx-persona` fixture does). `NINA_*` leaves the
System UI's own environment when the manifest is loaded, and Core withholds
`NINA_*` from every feature backend it starts, so her credential reaches her
process only.

A persona decision from L8 is acknowledged only when her current process
answers the latest `place` with exactly what was asked: the same visibility
and, when shown, the same rectangle (a hidden window may keep any geometry).
Answers to older revisions only show that she is alive; duplicates change
nothing. A Wayland client cannot see its own global position: it says
`ready <appId> nopos` and answers `-` for x and y. Then only size and
visibility are checked, and the position is the requested one, recorded as
not observed (`positionObserved` false). Under AGL the System UI asks
agl-shell for it (`AglShell::floating`): `set_app_float(app_id, x, y)` before
each new window of hers (one that hides is gone for the compositor),
`set_app_position` when her region moves while it is shown. A compositor geometry event (agl_shell v12
`app_geometry`, proposed upstream) would make it observed. A wrong answer fails the decision and reverts the layout, so the
shell, L8 and the screen agree. While she is down, the layout alone is
acknowledged and her region says so ("Nina is restarting…").

Her process is supervised:
- A placement not answered within 2 s, a line over 256 bytes (terminated or
  not), an answer to a revision never sent, a second `ready` and more than
  4 KiB of unread input are protocol failures. Each kills her, and she restarts.
- Restarts back off from 0.25 s, doubling to 4 s. The backoff resets only
  after she has stayed ready for 10 s.
- Nothing a previous process answered counts for the next one.
- Minimizing her only hides her window.

Attached (PLT-SUP step 2): in the car her view is a child of her group in Theia's supervision tree, as her view's own
user (`nina.view`), and connects to the System UI. The manifest names `"attach"` (the socket's absolute path) and
`"user"` in place of `exec` and `env`; the System UI listens there (0660) and takes connections from that user alone
(SO_PEERCRED, never by group); a newer one of hers replaces the older, which is closed without a word (a bye would end
her, and repeated restarts would stop her whole group). The socket's folder is the image's: `/run/ivx-ui`, 2750
agl-driver:nina (setgid: the socket takes group nina, so `nina.view` may connect); Qt makes it 0770, and the x is nothing on a
socket (revisor, 28 December 2026). The lines are the same, and one more: the supervisor does not give her `IVX_POINTER`, so
after its `speaks` lines the System UI says `pointer` when it has `IVX_POINTER=1`, and she shows her arrow (an older view
ignores it). Each connection starts from nothing, as a new process
does. A protocol failure is no kill: the System UI says `bye <why>` and closes, she ends with exit 1, and her supervisor
starts her again. A connection lost without a word is her restarting; the System UI stopping closes hers without a word,
and she connects to the next one by herself (`nina-car --ivx-attach PATH`). The System UI neither starts nor watches her
process: a frozen view is a known gap until the supervisor watches a child that is not a node (PLT-SUP open items).
NINA-P13..P15 test it with her view in the test's own process, so that a kill would end the test.

[`persona/main.cpp`](persona/main.cpp) (`ivx-persona`) is the reference
window host, used by the tests with a fixture item;
[`tests/system-ui/scripted-persona.sh`](../tests/system-ui/scripted-persona.sh)
is a scripted peer that the tests make wrong, late, silent or broken
(NINA-P03..P09). Nina's own host is
`nina-car` (nina-kiosk `qt/`, car build).

```sh
bazel-bin/system-ui/ivx-system-ui --persona /usr/share/ivx/components/nina.json ...
```

## The left pane

IVX-HMI 20.11a. One plugin at a time has it, with its presentation of the kind `pane`: the full height at the left, Home beside it in one
column without that plugin's card, an opened card in the middle too. `PresentationHost::setPane(plugin, size, now, under, middle)` carries it out: when no
finger is down, or `now`: `Folded` away, when its card is on Home, its `Container`, or `Over` the middle, which keeps its place under it. Folded away the plugin's view is kept as it is and is told
`model.folded` (a page: `ivx.folded`) before it is hidden, so that it can tell this from being left. Its tab has an outline while
it has the pane. A plugin that is off or has failed leaves no hole.

What a person asks of it by touch comes out of `PresentationHost` and decides nothing: `paneStep(by)`, a step of a swipe that ends at its size (below, "The
swipe"); `paneClosed()` and `paneHidden()`, the cross and the fold sign in its frame; `paneTurned()`, a finger that comes
down on the middle; and `paneAsked(plugin)`, its tab or its card, in place of a selection while somebody is connected to it.
What the pane covers entirely is not drawn: `Over` the middle, the cards of Home and of the settings and the view that is up there are not
`visible` until it is smaller again, and a film among them is paused as wherever nobody sees it. An animation of a view must have
`running: visible`, or it has the window drawn for nothing.
**Where a plugin opens** (20.11c) is its tip, read from its manifest when the person opens it: with a presentation of the kind `pane` the left
window, else (`viewOpened`) the middle with all that is free. The rules answer with what stands on the screen: one that says
`on_full: fold` (a radio) is folded away for a
view in the middle and is back when that view is no longer up, a film and navigation stay. Of two that would like the left window the one with the higher `priority` has it,
and of the same priority the one that was there first (20.11d); the other is in the middle and waits: it has the left window by itself when that is free
(closed, put away, or a film while the car drives), and what gave it up has it again (20.11e). The other in the middle, one that has to go there goes on
without beginning anew if its page `moves` (`middle` of `setPane`). While a finger is down nothing opens and nothing moves, but for a picture that
may not be shown and a call.
One with `reach: full` (Climate, Cabin) opens in the middle as one without a pane, and folds a radio away as they do. Two fingers to the left on
it there, with Nina open and nothing seen at the left, move it to the left window (`viewPut`), Home beside it; to the right
it is in the middle again, whole and under the top bar, so that a swipe and its opposite lead back and it is never `Over`. The left window it
has only if the rules give it: beside a radio that had made room for it, it stays in the middle, and the radio is there again. Folded away, its
tab or a deed of Nina's brings it back at the left; after its cross it opens anew in the middle. While the left window shows a plugin with a menu
and nothing in the middle has one, that menu is open in the top bar, and its page may ask for a node of it there too (`askView`).
One finger never asks for a size, but at the largest one, where the
top bar is hidden, two signs stand in the upper corners: Home, which asks for one size smaller, and Nina's orb while she is small.

[`PaneKeeper`](PaneKeeper.h) answers these from the rules of Experience ([`../experience/Pane.h`](../experience/Pane.h)): it gives them what
is asked, the car, the call and the card that is up, and `setPane` their answer. It is in a build that has the rules' engine: Bazel's, and
CMake's with `-DIVX_PANE_RULES=ON`, which is off as it stands and needs metis' runtime (meta-ivx `metis-rt`). The rules are read from
`/usr/share/ivx/experience.rules`, or `--rules FILE`. Without them, and in a build without the engine, nobody answers: there is neither
sign, and such a plugin opens in the middle. `pane_ui_test` does by touch what a person does. In the emulator F8 and F9 are two fingers on the pane ([`dials`](../dials/README.md)), by the
compositor's own road. Not tried: a real finger.
Nina asks for it by the plugin `screen` ([`ScreenByWord`](ScreenByWord.h), [`../plugins/screen`](../plugins/screen)), as a finger does, where that is installed.
By the same class the page of a plugin comes up after a deed of hers that the plugin took, without a word of hers; when it does not, and what the log says: that plugin's README.

## A page that comes by itself

Of a plugin that shows what is connected to the car, and only while it is (`visit` in its view's state, [`../ivi-core/README.md`](../ivi-core/README.md)). [`Visits`](Visits.h):
- Its page comes up once for each visit, by L8's `claim`, the road of what comes without a person's press. It waits while a call has the
  screen, on the settings, while the person types or has a finger down, and for a page that says it `holds` the screen; then it comes. Nothing is
  asked of the left window but what opening it from its button would ask.
- Left, it is not brought back. Its card stands on Home while the visit lasts, first and over the whole width, and Nina opens it by its name.
- While it is up and the visit lasts it is in use, touched or not: L8 does not take it away after its three minutes.
- When the visit ends, its page goes and what was up before is up again, if that is still open, else Home; with another page up nothing moves.
- That its process is away ends nothing; a new process of its counts anew. After a new session of L8's nothing comes that has come.

The log has `ivx-system-ui: visit: NAME comes up` and `NAME has gone`. `visits_ui_test`.

## What the log says of the layout

One line whenever it has come to rest in another form, with the rectangles as they were measured:

    ivx-system-ui: layout {"left":{"app":"navigation","rect":[0,0,480,400],"step":1},"middle":{"app":"hvac","rect":[480,62,480,338],"view":"simple"},"nina":{"open":true,"rect":[960,0,320,400]},"back_s":10}

A window that is not there is `null`, and so is the middle under a left window at step 2. `app` is the plugin, `home` or `settings`; `view` is what the
plugin's root item says in a property of that name, if it has one, and `starts` how often it began anew what plays in it (a page: `ivx.look({begun})`): the
same number before and after a film was moved, and it went on. `back_s`: after so many seconds the left window takes its width again. While it is folded
away there is `"folded":{"app":"web-radio","active":true}`: `active` is the plugin's own word that something of it goes on, `null` that nobody knows. A line
comes also when one of these changes.

## The swipe

IVX-HMI 20.11b. Two fingers that go sideways, or a mouse dragged with its left button while Ctrl is held, move the border of the window they
came down on by one step, left or right: the left window, the middle or Nina. What a step does is one function without Qt,
[`../experience/Borders.h`](../experience/Borders.h); the arrows, a word to Nina and her own window ask the same one, by
`PresentationHost::step(window, way)`. A Nina that the left window pushed small comes back when it gives the room back; one that the person
made small stays small, also over a start of the shell: that is kept in `~/.config/ivx/system-ui.json` on the image, in the file of `--kept` elsewhere,
and nowhere without it.
A tap on her sign opens her whenever the sign is there to be tapped, and writes a line to the log each time: with no line, the tap did not reach the shell.

[`../gesture/Swipe.h`](../gesture/Swipe.h) recognises it, here and in Nina's window, which tells the shell over the contract of her component
(`step left`, `step right`, version 3). It judges by where each finger came down and where it is, at each movement and at the lifting, so that a
machine that draws few frames does not lose it. What the fingers had touched is told that they are gone, and the step is made when the last one is
lifted. The mouse needs no other program. While Nina is small her sign is hers, and a swipe is too of which only one finger came down on it.

Two fingers on another program's window are the compositor's.

## The on-screen keyboard

Where the image has one ([`../keyboard`](../keyboard/README.md)), [`Keyboard.h`](Keyboard.h) tells it when it may come (parked only) and how
large it is: all that is beside Nina's panel, half of the height. For a field that it would cover it lifts the page, not Nina, and what is
measured of the layout stays as it was. A key is no touch of what is under it; a touch of anything but the field and the keys sends it away.

## The dials

[`Dials.h`](Dials.h) has the table: what a turn and a press do on Home, on a card, in settings and in a call. The
record says which of these it is (`Projection::dials`); the mark on Home is the System UI's own, like where Home is
scrolled to. They come from Theia, whichever window was touched last; in the emulator six keys stand in for them
([`dials/`](../dials/README.md)).

A page of the web engine is told of the dials instead, and may ask for both (`ivi-core/web/ivx.js`, "dial"); the sound
bubble's card does.

In settings the dial uses buttons, switches and choices. A slider and a text field are for the finger only.

`IVX_DIALS_REST=400` (off as it stands): a hand that is turning the right dial when the screen changes by something else
than its own turn turns on for nothing until the dials have rested that many ms (HMI-T04).

A move that is older than 300 ms when its turn comes, because this process or its Qt thread stood still, is for nothing (`Dials::told`).

Dials with screens of their own show what a turn of them is for now, and where they need a person (which one is the left one?) a line at
the lower edge says so ([`DialScreens.h`](DialScreens.h), `qml/DialsNotice.qml`).

## The arrow

A car has no mouse: neither the System UI nor Nina's window shows an arrow. `IVX_POINTER=1` leaves it, for a bench with a
mouse; Nina's component is given the same variable, or, attached, told it by the line `pointer` (above).

There Ctrl and a drag with the left button are the two fingers' swipe (below); no window draws arrows for it (the owner, 27 December 2026: "we don't need those crutches anymore").

## Audio

`AudioHost` is the System UI's side of AUD, chosen at start with `IVX_AUDIO_BACKEND`:

| Value | AUD is |
|---|---|
| `service` | `ivx-audiod`, reached on its port (`audiod/README.md`; `IVX_AUDIO_SOCKET` moves it). The product: the sound goes on when the System UI restarts |
| `simulated` | in this process, with no audio at all. The default, for host tests; the trace says SIMULATED |
| `pipewire` | in this process, on the live graph, until every image has the service. Never beside `ivx-audiod`: two would write the same properties |

Without the service, or with an unknown name, nothing is granted and
`audio.error` says why; the service is tried again until it answers.
Plugins that need `audio-focus/1` are accepted only with `service`. Each start of
AUD has a fresh random epoch, so what an earlier one granted is stale.

| Path | Direction | What |
|---|---|---|
| Functional adapters → AUD | requests | Register, request, renew and release focus, and report playback intent, directly: a plugin host on the port, test fixtures through `audio.policy()` |
| AUD → L8 | observation | `Experience::audio()` gets the confirmed audio state on every change, and a full snapshot when L8 (re)connects. L8 projects `audible` activities, independent of `applied` |
| L8 → AUD | observation | The activity context (activity and applied presentation), sent from L8's projection only when it changes. AUD records it and decides nothing on it |
| L7 → AUD | intent | The master volume and mute (`volume.down`, `volume.up`, `volume.mute`) under the applied control binding. The buttons send relative steps, so quick presses all count. L8 is not on this path |
| AUD → L7 | state | `audio.baseGain` and `audio.muted`, both confirmed. The control shows the base gain, never the ducked gain |

No QML names focus, leases or ducking; `audio_ui_test` checks that.
`Shell::dropExperience()` and `Shell::replaceExperience()` take L8 away and put a
new instance (a new session) in its place. AUD runs on alone in between, and the
new L8 is reconciled from a snapshot, with nothing replayed.

```sh
scripts/bazel test --lockfile_mode=error //tests/system-ui:audio_ui_test   # AUD-EXP-P01..P06
python3 audio/mutate.py --ui   # by hand: each wiring rule reverted must fail it
```

The full trace of a run is `aud-trace.txt`, and the P03 excerpt is
`aud-p03-trace.txt`. Both are in the test outputs and in `reports/` after
`scripts/ci host`.

## Engineering record

2026-12-21, branch `launcher/system-ui` on main `0e0ba2f` (PR #2 merged, with
Core's deferred teardown `652b31e`).

Commands:
- `scripts/bazel test --lockfile_mode=error //...`: 6/6 pass;
- `--runs_per_test=10` for `system_ui_test` and `lifecycle_test`: 10/10 each;
- `scripts/ci host`: exit 0. `reports/system-ui/` holds the screenshots.

| ID | Evidence | Status |
|---|---|---|
| UI-P01 | The surface is 1280×400. Measured item geometry: application (0,62,960,338), tabs (0,0,960,62), Nina (960,0,320,400). Screenshot `p03-home-cards`. | PASS (host) |
| UI-P02 | Launcher buttons for two independently generated features (radio, receiver) appear in descriptor order. A third feature is added and removed at run time with no shell edit. A duplicate identity is refused. | PASS (host) |
| UI-P03 | The Radio card sits in the media slot. Selecting Radio goes through L8 and shows the full presentation, confirmed after attachment and measurement (`p03-full-radio`, state C). Home brings the card back. Unknown and disabled targets are denied and their reason is shown. | PASS (host) |
| UI-P04 | Small, Nina is an orb among the tabs: application (0,62,1280,338) (`p04-home-minimized`). This holds while a presentation is shown. The orb restores the panel and `captureGranted` stays false. | PASS (host) |
| UI-P05 | Delayed readiness: the receiver stays pending while its backend starts. Home or a newer selection fences it and it is never attached. A backend crash, a QML failure after readiness, and removal while active all reconcile to Home with the reason shown; the other feature is unharmed. | PASS (host) |
| L8-P01 | `//experience:reference_test`, without Qt. | PASS |
| L8-P02 | The launcher reaches presentations only through L8 intents. No QML path calls the loader. | PASS (host) |
| L8-P03 | Pending, applied and failed are distinguished. Late and foreign acknowledgements are ignored (unit test). Delayed readiness is fenced (scenario). | PASS |
| L8-P04 | Removal, failure, generation change and rapid selection reconcile to a valid presentation. Nothing is replayed. | PASS |
| L8-P05 | Nina minimize/restore is independent of the active presentation. Nothing stops and no capture is granted. | PASS |
| L8-P06 | The `external` kind is accepted by L8. Without a compositor, L7 acknowledges it as failed. | OPEN (needs UI-P07) |
| L8-P07 | Policy lives only in `Reference`; QML and Core hold none. The boundary is `ivx::experience::Experience`. | PASS (by structure) |
| UI-P06–P09 | AGL shell, independent Wayland client, resize, projection. | NOT_RUN (needs the AGL compositor, QEMU) |

Not claimed:
- real Metis execution, projection, or board qualification;
- mockup parity for Vehicle and the contextual cards. Their slots
  are labelled "no feature" because Radio is the only Snapshot route in the
  contract.

### Contract review follow-up, 2026-12-22

PR #3, based on `12441af`. The L8 reference, System UI and Core lifecycle
tests each passed ten uncached runs. `scripts/ci host` passed all six targets.
The new scenarios exercise foreign epochs and feedback, stale registries,
delayed or failed Home, selection and disablement during QML replacement,
and a hidden full panel. Resizing the offscreen window to 1280×440 reports
a 376-pixel application height independently of the 336-pixel fixture request.

## In the image: CMake, agl_shell, the ready line

The image builds the System UI through ivx-hmi's top-level `CMakeLists.txt`
with its own compiler and libraries (Qt, PipeWire, libyaml and Wayland by
pkg-config, no network), and installs `/usr/bin/ivx-system-ui`. That build
has no SITL radio feature, which needs ivx's generated wire library and the
Radio scaffold. The shipped shell starts with no feature apps; `--sitl` says
so on stderr. Bazel builds it with the feature, as before.

When agl-compositor's protocol files are found, the System UI is the
compositor's shell client (`AglShell.cpp`, taken over from meta-ivx-emu's
ivx-shell):
- it binds `agl_shell`, makes Home's window the output's background, and
  sends ready after Qt's setup;
- it activates an application by its app id when it starts;
- the persona component's window floats over Home at her region (agl_shell v6, moved with v9).

Without `agl_shell` (a desktop session, the host tests), Home is an ordinary
window; with `IVX_REQUIRE_AGL_SHELL=1` it exits with status 3 instead (the
image sets it, so a missing Home is a failed unit). When another client
already holds `agl_shell` it always exits with status 3: agl-compositor
(05cf370) keeps a refused bind as its own state and then refuses the next
application's connection ("agl_shell has already been bound"), so no
ordinary window could follow; one shell client per compositor is the
unit's job. Once Home has drawn a frame and the compositor has been told ready,
it writes one line to stdout: `ivx-system-ui: home shown`.
