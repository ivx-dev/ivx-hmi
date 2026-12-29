# nina-qt: her screens as a Qt/QML view

nina-live `docs/design/qt-view.md`: her core is the presenter; this is a view of her panel over gRPC (`panel.v1`,
`proto/panel.proto`, a copy of fsttm-live's `api/panel/v1/panel.proto`). It draws what her panel says and sends what the
person did: no logic of hers. The parts that go to the car: her card frame and catalog (`qml/E*.qml`, one component per
element), a plugin's card from its data (`qml/PluginCard.qml`), her settings (`qml/PrefsCard.qml`), her pages
(`qml/HomePage.qml`, `qml/SettingsPage.qml`).

Her settings in a desktop window built with Qt WebEngine are Live's own page in a web view (`qml/SettingsWeb.qml`, her
panel's `side.html?page=settings`; the owner, 2026-12-24): the cards Plugins, Who is here today, Nina, Sound bubble and
Her models as on Live's host, and each plugin's own settings card (Google services's), answered by her core; her
Setup, narration and backups cards and Live's tabs left out of sight. `NINA_QT_SETTINGS=qt`: her Qt cards instead.

Her core may be the car's (`--core PATH/nina-car-core`, known by its name; the owner, 2026-12-24: Nina Qt the same as
the car's image, for faster tests): it is started with `-grpc` and no web, and with `-pages`, her pages' own door
(`core/carcore/pagedoor.go`, `proto/pages.proto`). `--core-args "-rules DIR"` gives it her rules. With `--pages DIR`
(an ivx-hmi checkout, until her pages move here) her settings are the car's own page, served unchanged under the car's
scheme (`ivx-card://settings/`) with its two scripts, and answered by her core at that door (`src/pagehost.cpp`): what
the page asks and what her panel tells it, as IVI Core passes them in the car. Her car cards are on her Home then, as
the car's Home has them (`qml/CarCard.qml`: the Agenda, its sign, title and the line its page gives, over the page as
a card), and one pressed opens over Home (`qml/CarPage.qml`, the car's opened card); a page with a state of its own
(the Agenda's list) is told it as IVI Core tells it (`ivx.told`), from her core's door.

    nina-qt --profile ID --core PATH/nina-car-core --core-args "-rules DIR" --pages PATH/ivx-hmi

    PATH=/path/to/qt6/tools/bin:$PATH cmake -S qt -B qt/build -G Ninja -DCMAKE_PREFIX_PATH=/path/to/qt6
    cmake --build qt/build && ctest --test-dir qt/build
    qt/build/nina-qt --core PATH/nina-local [--prepare PATH/run.sh]   her profiles: a picker, Add
    qt/build/nina-qt --core PATH/nina-local --profile ID               a profile's window (its GNOME launcher's)
    qt/build/nina-qt --core PATH/nina --config FILE                    one core of this window's own
    qt/build/nina-qt --panel 127.0.0.1:8771 [--token T] [--size 450x800]  a core running elsewhere

Her profiles (nina-live docs/design/qt-view.md step 7b) are folders under `$XDG_CONFIG_HOME/nina-qt/profiles/<id>/` (`~/.config`), each
her core's home (`nina-local -home DIR`), each with its socket `$XDG_RUNTIME_DIR/nina-qt/<id>.sock` and its launcher
`$XDG_DATA_HOME/applications/nina-<id>.desktop` ("Nina — <her account>"). One window per profile: launched again
(its launcher, the picker), its open window comes to the front (`<id>.app`, with the launch's activation token) and the
launch ends. One profile hears at a time: the one whose window was activated last (`$XDG_RUNTIME_DIR/nina-qt/front`);
the others are aside (her core's "aside": this machine's microphone and speaker hers no more; "Another Nina window has
the microphone").

Qt 6.8 or later: QtQuick, QuickControls2 (Basic), Svg, Network; QtGrpc and QtProtobuf (with their well-known types) for
the gRPC port; protoc must take `optional` in proto3 (3.15, or 3.12 with `--experimental_allow_proto3_optional`). Her
scenes are WebP: without Qt's WebP image plugin (qtimageformats) a card shows her dark ground alone.

- `src/port.h`: the one place that knows the transport. Every message comes to the view as its protojson (json_name
  keys, keyed lists, a oneof as its one key), int64 read back as numbers in one place. `grpcport.*` (QtGrpc, h2c, her
  token as `authorization: Bearer …`), `fakeport.*` (her panel's rules, for the unit tests).
- `src/screen.*`: what her screens show, followed as `nina-presenter.js` follows it and written as the person changed
  it (a card closed: a drop by its key; opened or docked: `open_guest` with `open_was`).
- `src/probe.*`: the test probe, on only with `NINA_QT_PROBE=127.0.0.1:PORT` and only in a build with
  `-DNINA_QT_PROBE=ON` (the default; a release build turns it off). Its contract and the objectNames are nina-testing's
  `tests/qt/qt.mjs`.
- `--fake DIR`: a panel faked in the process from DIR's `*.protojson.json`, for a look while developing (the suite runs
  the gRPC port, through fsttm-live's panel-bridge).

Tests (`ctest`, offscreen): `tst_port` (the reading; the copies equal fsttm-live's with `-DFSTTM_LIVE_DIR`),
`tst_screen` (the record's rules), `tst_ivx` (nina-car --ivx-control as the System UI drives it), `tst_ivxnopos` (contracts 2 and 4 in process), `tst_doorlook` (day and night at the door, its reconnects), `tst_qml` (her catalog, the host's card, Home, Settings, her chat), `tst_grpcjson` (fsttm-live's
protojson fixtures through QtProtobuf's typed messages and back, the same).

## Whoever is here, in any area

One rule for every person and every area, desktop and car (`qml/FaceView.qml`, `film`): the frames are Nina Live's own
(896×1120), never cut or scaled beforehand, and are fitted as they are drawn, by the area's proportion. At their own 4:5
they are whole; a narrower area cuts their sides, a wider one their bottom; the head (`FaceView.head`, a part of the
frame) is always whole, so an area too wide or too narrow for it has the frames scaled into it, in the middle. A person
is added in Nina Live alone, drawn to the same frame. `tests/tst_fit.qml` holds the rule.

## Her chat, desktop and car

- **Places** (`Presenter.lines`, `qml/Chat.qml`): a line has its place when it comes, by its id, and is drawn by one
  delegate as long as it is there. To the eye it only ever goes up, in a slide. A line that grows pushes up what is above
  it; one that gets shorter, or is taken back (what was heard was her own voice), leaves its room empty: what is under it
  comes up, else the next words fill it. What she says after words of the person's is under them, in a line of its own,
  though it is the same reply.
- **Fade** (`Chat.seen`, `shaders/chat.frag`): nothing at the top of its part, whole from Live's 35% of it down, in a low
  area from less; its part begins at about 92% of her height, but never higher than her
  bar's lower edge (the car's 320×400: about 86%): no word is seen behind her name and her buttons. An open card is not
  faded. The software renderer has no shader: each line is then as faint as its middle.

`tests/tst_chat.qml` holds both, at 320×400 and at 450×800, frame by frame.

## Her car panel (`-DNINA_QT_CAR=ON`)

A car's System UI hosts her panel as an item: `CarPanel` (module `Nina`), 320×400, the right quarter of a 1280×400
display. Her face and conversation, compact; her tools' cards over her face; no top
bar, pages, glyphs or typing of its own; hidden (minimized), her stream and state run on. Tab, Backtab and Return move
through its controls (a dial).

    cmake -S qt -B build-car -G Ninja -DCMAKE_PREFIX_PATH=/path/to/qt6 -DNINA_QT_CAR=ON -DNINA_QML_DIR=lib/qt6/qml
    cmake --build build-car && ctest --test-dir build-car && cmake --install build-car --prefix /usr

The car build is the module `Nina` shared (`NINA_QML_DIR/Nina`: its plugin, backing library, qmldir, types) and
`nina-car`, without the desktop's parts (profiles, senses, the core launcher, the probe, `Main` and `Picker`). The
System UI imports `Nina` and places `CarPanel`; the module makes its own connection from the environment: `NINA_GRPC`
(her core's panel, `unix:/path` or `host:port`), `NINA_TOKEN`, `NINA_ASSETS` (her www: personas/, nina-icons.js).

    import Nina
    CarPanel { x: 960; y: 0; width: 320; height: 400 }

`nina-car` shows it by itself and renders it (both builds):

    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=rhi nina-car --fake qt/tests/fixtures --talk [--card] --shot car.png

### In her own window: the IVX persona component (`--ivx-control`)

The IVX System UI starts her as its mandatory persona component (contract `ivx.persona/1`, ivx-hmi
`system-ui/PersonaComponent.h`), in her own window, updated on her own. The car build installs her manifest,
`share/ivx/components/nina.json`: `exec` is `nina-car --ivx-control` (absolute: the prefix installed to, DESTDIR
not in it), `env` is
`NINA_GRPC` (`-DNINA_IVX_GRPC=...`, by default `127.0.0.1:8771`); `NINA_PAGES` (`-DNINA_IVX_PAGES=...`, by default `unix:/run/nina/pages.sock`: her pages' door, for day and night alone); `NINA_TOKEN` comes from the System UI's own
environment, never from the manifest. Her www (`share/nina/www`: personas/, nina-icons.js) and the module are found
beside her binary, wherever the prefix is.

On stdin/stdout, one line each way (at most 256 bytes; anything else on stdin is ignored):

    nina-car -> System UI   ivx.persona/1 ready ivx-nina                 her frameless window exists (app id ivx-nina)
    System UI -> nina-car   place <rev> <x> <y> <w> <h> <visible 0|1>    the persona region, global coordinates
    nina-car -> System UI   applied <rev> <x> <y> <w> <h> 1              shown there, after the next frame
                            applied <rev> <x> <y> <w> <h> 0              hidden, at once; her core, stream and state run on

Contract 2's lines are hers only after the System UI has said `speaks 2` (it kills her for a line it does not know,
she ignores one she does not know: each side lands when it is ready):

    System UI -> nina-car   speaks 2                                     any time after her ready line
    nina-car -> System UI   state asleep|awake|hearing|speaking|away     at once, and at each change (away: her core
                                                                         does not answer): what stands for her in its bar
                            ask small                                    her button: the System UI hides her by `place`
                            ask hear                                     a hand turned to her: her face tapped, or her microphone
                                                                         switched on; it opens nothing that a person switched off

`ask home` and `ask settings` are no longer said: Home and Settings are the car's top bar's, not buttons on her picture
(the owner, 24 December 2026; ivx-docs HMI 20.3). The System UI may go on taking them.

Contract 4's lines (ivx-docs IVX-HMI-DAY v0.1 §2), after `speaks 4`: day and night as her core has them, for the
System UI's Appearance:

    System UI -> nina-car   speaks 4
    nina-car -> System UI   look auto|light|dark                         the person's choice in her settings: at once, at each change
                            daynight day|night                           the car's DayNightMode as her core heard it; none before

She reads them at her pages' door (`--door unix:/path`, or `NINA_PAGES`; `doorlook.h`, PageHost's car mode), because
her typed panel is fsttm-live's, pinned, and has no appearance. In a car the door carries her settings page alone
(nina-car's `-pages-group`), and she asks it nothing but `/api/appearance {do: "state"}` and its `appearance` events.
Without `--door` neither line is said, and the System UI keeps Auto dark. Its mutations, and her chat's: `NINA_QT_BUILD=... python3 mutate.py [NAME-PART]`.

For her view: `Presenter.mood`, `Presenter.hostAsks` (show her make-small button only then) and `Presenter.askHost("small")`, `Presenter.askHost("hear")`.

stdin closed: she ends within 1 s. She never restarts herself (the System UI does). Under Wayland (AGL) the
compositor places her by app id (`--app-id`, default `ivx-nina`), so the position she reports is the placed one. On
the host, with the System UI too:

    nina-car --ivx-control --fake qt/tests/fixtures --talk        # or --panel ADDR (NINA_GRPC)
