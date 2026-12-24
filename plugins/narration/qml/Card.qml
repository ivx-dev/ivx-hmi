import QtQml
import IVX.Catalog

// Home: a small card, only its head: the newest step and how it ended.
Content {
    id: card
    readonly property Trace trace: Trace { model: card.model }
    line: trace.newest || (card.model.state.steps ? qsTr("Nothing yet") : "")
}
