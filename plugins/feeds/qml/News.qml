import QtQml

// What the card and the panel share: the state in words, and how long ago each story was.
QtObject {
    id: news
    required property QtObject model

    readonly property var now: model.state
    readonly property string phase: now.phase ?? ""  // loading, ready, offline, none on
    readonly property var stories: now.stories ?? []
    readonly property var publishers: now.publishers ?? []

    readonly property string line: ({
        loading: qsTr("Reading the news…"),
        ready: stories.length ? qsTr("The newest stories") : qsTr("No news"),
        offline: qsTr("No publisher can be reached"),
        "none on": qsTr("Every publisher is switched off")
    })[phase] ?? ""
    // What Nina can be asked here (protocol/INTENTS.md); while she cannot be reached, nothing.
    readonly property var asks: now.asks ?? []
    readonly property string doing: now.doing ?? ""
    readonly property string doingWith: now.with ?? ""
    readonly property string refused: now.refused ?? ""

    // In one line; the publisher first, since the end of a long line is cut.
    readonly property string newest: phase === "ready" && stories.length ? qsTr("%1: %2").arg(stories[0].publisher).arg(stories[0].title) : ""
    // In place of a list that has nothing.
    readonly property string empty: stories.length || phase === "loading" || !phase ? "" : ({
        offline: qsTr("The news comes back by itself when a publisher can be reached."),
        "none on": qsTr("Switch on at least one in the settings.")
    })[phase] ?? qsTr("The publishers have no story of the last two days.")
    // Those that are switched on and could not be read.
    readonly property string missing: publishers.filter(p => ["not reached", "refused", "not understood"].includes(p.reading)).map(p => p.name).join(", ")

    property real clock: Date.now() / 1000
    property Timer minute: Timer {
        interval: 20000
        running: true
        repeat: true
        onTriggered: news.clock = Date.now() / 1000
    }
    onNowChanged: clock = Date.now() / 1000

    function ago(published) {
        if (!published) return ""
        const minutes = Math.max(0, Math.floor((clock - published) / 60))
        return minutes < 1 ? qsTr("now") : minutes < 60 ? qsTr("%1 min").arg(minutes) : qsTr("%1 h").arg(Math.floor(minutes / 60))
    }
    function items() {
        return stories.map(s => ({key: s.key, name: s.title, words: s.publisher, time: ago(s.published)}))
    }
}
