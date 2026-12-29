import QtQml
import IVX.Catalog

// Home: a small card, only its head: the newest step and how it ended. Before the first one it says nothing, and is not there.
Content {
    id: card
    readonly property Trace trace: Trace { model: card.model }
    line: trace.newest
}
