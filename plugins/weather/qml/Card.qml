import QtQml
import IVX.Catalog

// Home: a small card, with the words of Nina Live's weather card.
Content {
    id: card
    readonly property Weather weather: Weather { model: card.model }
    line: weather.sentence
    standIn: weather.ready && weather.invented
}
