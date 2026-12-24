import QtQml
import IVX.Catalog

// Home: Nina Live's Sensors card, folded: only its head.
Content {
    id: card
    readonly property Air air: Air { model: card.model }
    line: air.line
    standIn: model.state.standIn === true && air.zones.length > 0
}
