# The catalog: what plugin panels are made of

`import IVX.Catalog` in a plugin's `Card.qml` and `Panel.qml`. With it every plugin looks the same, and the look is
changed in one place, `Look.qml`. The module is inside `libivi-core.a`; a plugin ships none of it.

```qml
import IVX.Catalog

Content {
    id: panel
    line: qsTr("Playing")       // under the title, in the head that IVI Core draws
    tone: "good"                // good, warn, or nothing
    Heading { text: panel.model.state.name ?? "" }
    Button { objectName: "my-radio.stop"; icon: "stop"; enabled: panel.model.available; onPressed: panel.model.call("stop") }
}
```

| Element | For | Says |
|---|---|---|
| `Content` | the root: `model`, `line`, `tone`; its elements stand under each other and scroll | |
| `Row` | a `label` and elements beside each other; they do not wrap | |
| `Heading`, `Text`, `Note`, `Warn`, `Empty` | `text`: what it is about, words, an explanation, a caution, nothing yet | |
| `Button` | `text`, `icon`, `ghost` (the second one), `busy` | `pressed()` |
| `Switch`, `Toggle` | `on`: at once, or saved with its form | `toggled(on)` |
| `Choice` | one of a few: `options` (words or `{key, text}`), `value` | `chosen(key)` |
| `Slider` | `value`, `from`, `to`, `step`, `unit` | `moved(value)`, once, when the finger is lifted |
| `Field` | `value`, `kind` (text, number, url, secret), `hint` | `changed(value)`, when the typing has ended |
| `Pill` | a state beside a name: `text`, `tone` | |
| `List` | `items` of `{key, name, words, time, mark, on, warn}`, `tiles`, `choosable` | `chosen(key)` |
| `Image` | `from`: the plugin's resources or `data:`, never the network | |
| `Code` | `rows`: a code to scan, a text of 0 and 1 per row | |

An element shows what is, not what was asked: a `Switch` moves when the state says so. Text is never markup.
The words for `icon` are in `Symbol.qml`; an unknown one gives the sign of any app.

`Look`, `Symbol` and `Frame` are not for plugins. `tests/catalog/lint.py`, in the gate, refuses them there, and every
import but `IVX.Catalog` and `QtQml`, and a colour, font or radius of a plugin's own. Its `NOT_YET` names the panels
from before the catalog; it only gets shorter.

## What IVI Core adds

`Registry::present(id, kind)` gives a `Frame` with the plugin's `Content` in it: the ground, the icon, the title, the
line, and "Starting…" or "Not answering. This may be old." while the process is not there. Whoever places it sets
`expandable`, `closable` and `configurable`, and takes the signals `expand()`, `close()` and `configure()`; without
them the head does nothing. Its parts are `NAME.head`, `NAME.name`, `NAME.line`, `NAME.configure` and `NAME.close`.

`present(id, "settings")` gives the settings of any plugin that declares `settings:` in its `plugin.yaml`
(`Settings.qml`); the plugin writes no QML for it. A change is sent at once, alone; its parts are `NAME.set.KEY`.

`//tests/catalog:catalog_test` has every element; its pictures are in the test's outputs.
