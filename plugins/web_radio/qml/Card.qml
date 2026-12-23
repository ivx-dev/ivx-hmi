import QtQml
import IVX.Catalog

// Home: only its controls and what plays, as Live's Radio there.
Content {
    id: card
    readonly property Radio radio: Radio { model: card.model }
    line: radio.line

    Buttons { radio: card.radio }
    Trouble {
        objectName: "web-radio.problem"
        visible: text !== ""
        text: card.radio.problem
    }
}
