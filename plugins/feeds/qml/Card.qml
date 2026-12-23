import QtQml
import IVX.Catalog

// Home: the two newest titles, each with whose it is.
Content {
    id: card
    readonly property News news: News { model: card.model }
    line: news.line
    tone: news.tone

    Empty {
        objectName: "feeds.empty"
        visible: text !== ""
        text: card.news.empty
    }
    List {
        objectName: "feeds.newest"
        choosable: false
        items: card.news.items(2)
    }
}
