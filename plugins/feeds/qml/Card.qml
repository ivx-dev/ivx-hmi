import QtQml
import IVX.Catalog

// Home: a small card, only its head, as Nina Live's timers (nina-cards.js): the newest title and whose it is. One button at its
// end: she reads the news.
Content {
    id: card
    readonly property News news: News { model: card.model }
    line: news.refused || news.newest || news.line
    over: true
    act: Ask {
        objectName: "feeds.ask.read"
        news: card.news
        wish: "read"
        width: visible ? implicitWidth : 0
        height: visible ? implicitHeight : 0
    }
}
