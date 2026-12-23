import QtQml
import IVX.Catalog

// Home: a small card, only its head, as Nina Live's timers (nina-cards.js): the newest title and whose it is.
Content {
    id: card
    readonly property News news: News { model: card.model }
    line: news.newest || news.line
    tone: news.tone
}
