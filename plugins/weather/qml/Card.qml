import QtQml
import IVX.Catalog

// Home: the weather now, or why there is none.
Content {
    id: card
    readonly property Weather weather: Weather { model: card.model }
    line: weather.line
    tone: weather.tone

    Heading {
        objectName: "weather.title"
        visible: text !== ""
        text: card.weather.title
    }
    Warn {
        objectName: "weather.place"
        visible: text !== ""
        text: card.weather.caution
    }
    Note {
        objectName: "weather.how"
        visible: card.weather.phase === "off"
        text: qsTr("Open it to allow the car's area to be sent.")
    }
}
