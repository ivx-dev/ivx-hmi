import QtQml
import IVX.Catalog

// The full presentation: what plays, and the stations to choose from.
Content {
    id: panel
    readonly property Radio radio: Radio { model: panel.model }
    line: radio.line
    tone: radio.tone

    Heading {
        objectName: "web-radio.title"
        text: panel.radio.title
    }
    Warn {
        objectName: "web-radio.problem"
        visible: text !== ""
        text: panel.radio.problem
    }
    Controls { radio: panel.radio }
    List {
        objectName: "web-radio.station"
        tiles: true
        choosable: panel.radio.available && panel.radio.pending === ""
        items: panel.radio.stations.map(s => ({
            key: s.id, name: s.name, words: s.aside ? qsTr("gave no sound") : s.genre, warn: s.aside,
            on: panel.radio.active && panel.radio.station === s.id
        }))
        onChosen: key => panel.radio.play(key)
    }
}
