import QtQml
import IVX.Catalog

// Home: what is set, the driver's number and the passenger's, and nothing else (the owner, 24 December 2026).
Content {
    id: card
    readonly property Air air: Air { model: card.model }
    line: air.zones.length ? "" : air.line

    Numbers {
        objectName: "hvac.numbers"
        visible: card.line === ""
        values: ["driver", "passenger"].map(seat => air.degrees(air.zones.find(zone => zone.name === seat)?.set))
        marked: card.model.state.standIn === true
    }
}
