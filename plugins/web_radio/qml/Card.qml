import QtQml
import IVX.Catalog

// Home: what plays, or why it does not, and its controls.
Content {
    id: card
    readonly property Radio radio: Radio { model: card.model }
    line: radio.line
    tone: radio.tone

    Heading {
        objectName: "web-radio.title"
        visible: card.radio.problem === ""
        text: card.radio.title
    }
    Warn {
        objectName: "web-radio.problem"
        visible: text !== ""
        text: card.radio.problem
    }
    Controls { radio: card.radio }
}
