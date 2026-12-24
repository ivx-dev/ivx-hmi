import QtQml
import IVX.Catalog

// Home: what plays, or why nothing does, and its controls beside it.
Content {
    id: card
    readonly property Radio radio: Radio { model: card.model }
    line: radio.problem || radio.line
    beside: true

    Buttons { radio: card.radio; topPadding: 0 }
}
