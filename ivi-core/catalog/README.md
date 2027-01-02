# The catalog: what plugin panels are made of

`import IVX.Catalog` in a plugin's `Card.qml` and `Panel.qml`. It is a port of Nina
Live's cards (nina-kiosk, `ha-ui/www/nina`: `nina-ui.js`, `nina-domain-card.js`), with her numbers; a size is hers
times `Look.scale`, the one place for it. Nobody designs here: an element that is missing is looked for there first.
The module is inside `libivi-core.a`; a plugin ships none of it.

```qml
import IVX.Catalog

Content {
    id: panel
    line: qsTr("Playing")       // under the title, in the head that IVI Core draws
    Controls {
        Button { objectName: "my-radio.stop"; icon: "stop"; enabled: panel.model.available; onPressed: panel.model.call("stop") }
    }
}
```

| Element | For | Says |
|---|---|---|
| `Content` | the root: `model`, `line`, `standIn` (what `line` says is not the car's own: it gets a dark ground); its elements stand under each other and scroll | |
| `Controls` | the row of round buttons under the head | |
| `Trouble` | `text`: one short line, what went wrong with what was asked | |
| `Row` | a `label` and elements beside each other; they do not wrap | |
| `Beside` | two columns of elements, for the face with the room: `first: [...]`, a list, and in the other what is open of it; `share` of the width | |
| `Heading`, `Text`, `Note`, `Warn`, `Empty` | `text`: what it is about, words, an explanation, a caution, nothing yet | |
| `Button` | `text`, `icon`, `ghost` (the second one), `busy` | `pressed()` |
| `Switch`, `Toggle` | `on`: at once, or saved with its form | `toggled(on)` |
| `Choice` | one of a few: `options` (words or `{key, text}`), `value` | `chosen(key)` |
| `Slider` | `value`, `from`, `to`, `step`, `unit` | `moved(value)`, once, when the finger is lifted |
| `Field` | `value`, `kind` (text, number, url, secret; shown: a secret that is shown), `hint`, `allowed` (a panel gives it `model.typing`) | `changed(value)`, when the typing has ended |
| `Pill` | a state beside a name: `text`, `tone` | |
| `List` | `items` of `{key, name, words, time, mark, signs, on, warn}` (`signs`: names of `Symbol.qml`, at the row's end), `tiles`, `choosable` | `chosen(key)` |
| `Image` | `from`: the plugin's resources or `data:`, never the network | |
| `Code` | `rows`: a code to scan, a text of 0 and 1 per row | |
| `Projection` | a phone's own picture (Android Auto, later CarPlay): `socket`, its plugin's frame socket; `generation`, the session's (0: none). Only in a full face: in a card or a simple face it does not connect and shows nothing (AA-T01). It shows a frame's crop, the video less the margins declared to the phone, or all of it. Frames of another generation are not shown; a touch on the picture goes back stamped with the generation shown, in the item's units across the picture. Its rules: `ivi-core/ProjectionSurface.h`; its test: `tests/catalog:projection_test` | `showing`, `picture` |

An element shows what is, not what was asked: a `Switch` moves when the state says so. Text is never markup. A `Text` shows six lines and no sign that there are more: a panel that shows whole passages sets `maximumLineCount`.
The words for `icon` are in `Symbol.qml`; an unknown one gives the sign of any app.

**Day and night** (ivx-docs IVX-HMI-DAY): `Look.qml` has two palettes, Solarized dark (`night`) and light (`day`), behind the same
roles; its `mode` chooses, and IVI Core sets it in each plugin's engine as the System UI says (`Registry::setMode`). An element names
roles only, never a colour; `tests/theme` checks both palettes, their contrast, and that no element writes a colour. A card's
picture is not faded into the ground: only Nina's own picture flows into it, at her window's edge (nina-qt FaceView; the owner,
28 December 2026).

`Look`, `Symbol`, `Line`, `Words` and `Frame` are not for plugins. `tests/catalog/lint.py`, in the gate, refuses them there, and every
import but `IVX.Catalog` and `QtQml`, and a colour, font or radius of a plugin's own. Its `NOT_YET` names the panels
from before the catalog; it only gets shorter.

## The card

It is as high as its content (`Frame.implicitHeight`), at least 64 of Live's pixels; a card with a `line` and no element
is only its head, as Live's Timers. In `plugin.yaml`, under `view`:

```yaml
title: Radio                    # at most 12 characters
scene: music                    # only for a page that keeps a picture as its ground: scenes/ has music and explain; another is plain
focus: 92% 55%                  # where a card cuts that picture; the open panel shows its middle
presentations:
  - {id: card, kind: card, compact: true}   # Live's smallest: no head, its icon and then the title and `line`, in two
                                            # lines at most; elements under them, with `beside: true` at the end of
                                            # the line, without a `line` in its place (Numbers: read at a glance);
                                            # with neither it has nothing to say, and is not on Home meanwhile
```

`{id: full, kind: full, head: false}`: an open panel without the head, with only the cross over it at the top right; while it has a `line`
or does not answer, the head is there and says so. With `edge: true` as well its content has the panel from edge to edge, for a film. In a
pane the cross is then at the bottom right, and a page keeps that corner free (40 px).

Where a card stands on Home, and that all but the weather's share a row, is Home's to say (`system-ui/HomeColumn.h`).

A page has no picture behind it: its ground is the palette's, as Home's, for a picture diverts the attention in a car (the owner, 29 December
2026). The radio (`scene: music`) and the car's manual (`scene: explain`) keep theirs for now; `scenes/` has no other, and a manifest that names one is
read, and is plain. The scenes are Nina's (NOTICE). Nothing is put over them, and they do not fade into the ground: put no ground of your own over them.
Words on a scene are light with a dark edge, by day and night alike, as on Live's cards; all others have the mode's ink and no edge.
`Words.qml` finds it out by itself, a view says nothing; a page of Live's cards says it once (`live-look.js`, `dress(sheet, {picture: true})`).

## What IVI Core adds

`Registry::present(id, kind)` gives a `Frame` with the plugin's `Content` in it: the ground, the icon, the title, the
line, and "Starting…" or "Not answering. This may be old." while the process is not there. When the supervisor has
stopped it, the head says so and has "Start again" (`NAME.start`; not on a compact card), for a person. Whoever places it sets
`expandable`, `closable` and `configurable`, and takes the signals `expand()`, `close()` and `configure()`; without
them the head does nothing. Its parts are `NAME.head`, `NAME.name`, `NAME.line`, `NAME.configure` and `NAME.close`.

`present(id, "settings")` gives the settings of any plugin that declares `settings:` in its `plugin.yaml`
(`Settings.qml`); the plugin writes no QML for it. A change is sent at once, alone; its parts are `NAME.set.KEY`.
Text is typed only while `model.typing`: the car is known to be parked.

`//tests/catalog:catalog_test` has every element; its pictures are in the test's outputs.
