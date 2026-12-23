import QtQuick

// Until the common frame and catalog are there: the headlines, and nothing of a look.
Item {
    id: panel
    required property QtObject model
    readonly property var stories: model.state.stories ?? []
    Text {
        objectName: "feeds.title"
        text: !panel.model.available ? panel.model.link
            : panel.stories.length ? panel.stories[0].title
            : panel.model.state.phase === "loading" ? "Reading the news…"
            : panel.model.state.phase === "offline" ? "No publisher can be reached"
            : panel.model.state.phase === "none on" ? "Every publisher is switched off" : "No news"
        textFormat: Text.PlainText
    }
}
