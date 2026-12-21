# IVX System UI (L7), host SITL

The persistent Qt Quick System UI, per
[System UI Engineering Prototype v0.1](https://github.com/ivx-dev/ivx-docs/blob/main/design/IVX-HMI/IVX_System_UI_Engineering_Prototype_v0.1.md).
It runs at 1280×400.

| Part | Role |
|---|---|
| [`FeatureModel`](FeatureModel.h) | Core's registry as a QML list model, with a revision. It updates in place while the set of features is unchanged. |
| [`LayoutManager`](LayoutManager.h) | Requests the fixture geometry and measures the attached Qt scene for feedback. Expanded: main area 910 wide, Nina 370, top bar 64. Minimized: main area 1280. |
| [`PresentationHost`](PresentationHost.h) | L7's side of the L8 boundary. It turns gestures into intents and executes L8's decisions (Core readiness, then QML attachment and layout). It acknowledges each result with the decision ID. It decides nothing itself. |
| [`qml/`](qml) | The window, top bar (launcher from the registry, status, clock, mic), the Home grid and Nina's panel. Nina's panel is a labelled placeholder until Nina's native Qt view (nina-controller's `qt/` in nina-kiosk) is adapted to it. |
| [`Shell.h`](Shell.h) | The process wiring: Core, L8, the L7 parts, and the QML engine. |

A feature joins the System UI through the `ui` block of its manifest. See the
`ui` and `card` attributes of `ivx_feature` and
[Radio's `ui.json`](../features/radio/ui.json). The block gives:
- the name, icon and order;
- whether the feature appears in the launcher;
- its presentations, each with a kind: `full` (Panel.qml) or `card`
  (Card.qml, placed in a Home region: navigation, media, vehicle or context).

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

## Nina: the persona component

Nina is mandatory and is started with L8 when the System UI starts. Core does
not discover her. She runs as a separate process with her own window, so she
can be updated (Mender) and restarted independently of the System UI, and the
System UI places that window over its persona region (370×336 under the
header, at (910,64) when expanded). The contract is `ivx.persona/1`; its text
is in [`PersonaComponent.h`](PersonaComponent.h). In short:
- **Manifest:** id, kind `persona`, contract, mandatory, version, appId, exec and env.
- **Messages:** `ready <appId>`, then `place <rev> x y w h visible`, answered by
  `applied <rev> x y w h visible` from her window.

The manifest's `exec` is an absolute path, and the manifest may set `NINA_*`
variables only. Her process does not inherit the System UI's environment, only
the session and display variables and `NINA_*` (her token comes that way, from
L8's environment). So no library, plugin or QML path of the System UI can load
another Qt into her process.

A persona decision from L8 is acknowledged only when her window reports the
placement applied. While she is down, the layout alone is acknowledged and
her region says so ("Nina is restarting…"). The System UI restarts her with a
bounded backoff, and minimizing her only hides her window.

[`persona/main.cpp`](persona/main.cpp) (`ivx-persona`) is the reference
window host, used by the tests with a fixture item. Nina's own host is
`nina-car` (nina-kiosk `qt/`, car build).

```sh
bazel-bin/system-ui/ivx-system-ui --persona /usr/share/ivx/components/nina.json ...
```

## Engineering record

2026-12-21, branch `launcher/system-ui` on main `0e0ba2f` (PR #2 merged, with
Core's deferred teardown `652b31e`).

Commands:
- `scripts/bazel test --lockfile_mode=error //...`: 6/6 pass;
- `--runs_per_test=10` for `system_ui_test` and `lifecycle_test`: 10/10 each;
- `scripts/ci host`: exit 0. `reports/system-ui/` holds the screenshots.

| ID | Evidence | Status |
|---|---|---|
| UI-P01 | The surface is 1280×400. Measured item geometry: application (0,64,910,336), top bar (0,0,910,64), Nina (910,0,370,400). Screenshot `p03-home-cards`. | PASS (host) |
| UI-P02 | Launcher buttons for two independently generated features (radio, receiver) appear in descriptor order. A third feature is added and removed at run time with no shell edit. A duplicate identity is refused. | PASS (host) |
| UI-P03 | The Radio card sits in the media slot. Selecting Radio goes through L8 and shows the full presentation, confirmed after attachment and measurement (`p03-full-radio`, state C). Home brings the card back. Unknown and disabled targets are denied and their reason is shown. | PASS (host) |
| UI-P04 | Minimize gives application (0,64,1280,336) and shows the mic (`p04-home-minimized`, mockup B). This holds while a presentation is shown. The mic restores the panel and `captureGranted` stays false. | PASS (host) |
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
- mockup parity for Navigation, Vehicle and the contextual cards. Their slots
  are labelled "no feature" because Radio is the only Snapshot route in the
  contract.

### Contract review follow-up, 2026-12-22

PR #3, based on `12441af`. The L8 reference, System UI and Core lifecycle
tests each passed ten uncached runs. `scripts/ci host` passed all six targets.
The new scenarios exercise foreign epochs and feedback, stale registries,
delayed or failed Home, selection and disablement during QML replacement,
and a hidden full panel. Resizing the offscreen window to 1280×440 reports
a 376-pixel application height independently of the 336-pixel fixture request.
