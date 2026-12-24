import QtQml
import IVX.Catalog

// Home: only its head, with two numbers.
Content {
    id: card
    readonly property Air air: Air { model: card.model }
    line: air.line
    standIn: model.state.standIn === true && air.zones.length > 0
}
