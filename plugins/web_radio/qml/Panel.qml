import QtQml
import IVX.Catalog

// The full presentation: the same, and its stations as tiles, as on Live's Music page.
Content {
    id: panel
    readonly property Radio radio: Radio { model: panel.model }
    line: radio.line

    Buttons { radio: panel.radio }
    Trouble {
        objectName: "web-radio.problem"
        visible: text !== ""
        text: panel.radio.problem
    }
    List {
        objectName: "web-radio.station"
        tiles: true
        choosable: panel.radio.available && panel.radio.pending === ""
        items: panel.radio.stations.map(s => {
            const on = panel.radio.active && panel.radio.station === s.id
            return {key: s.id, name: s.name, words: on ? qsTr("▶ playing") : s.aside ? qsTr("no sound") : s.genre, warn: s.aside, on: on}
        })
        onChosen: key => panel.radio.play(key)
    }
}
