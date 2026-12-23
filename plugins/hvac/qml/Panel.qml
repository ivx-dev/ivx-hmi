import QtQml
import IVX.Catalog

// The same opened: a block a zone.
Content {
    id: panel
    readonly property Air air: Air { model: panel.model }
    line: air.zones.length ? qsTr("the car's cabin") : air.line

    Warn {
        objectName: "hvac.standIn"
        visible: panel.model.state.standIn === true
        text: qsTr("Stand-in: not this car's air")
    }
    List {
        objectName: "hvac.zones"
        tiles: true
        choosable: false
        items: panel.air.zones.map(z => ({key: z.name, time: z.name, name: panel.air.degrees(z.celsius), words: [panel.air.set(z), panel.air.fan(z)].filter(s => s).join(" · ")}))
    }
}
