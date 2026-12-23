import QtQml
import IVX.Catalog

// Home: a small card, only its head, with the line of Nina Live's weather card.
Content {
    id: card
    readonly property Weather weather: Weather { model: card.model }
    line: weather.sentence
    tone: weather.tone
}
