import QtQml
import IVX.Catalog

// The full presentation: the newest stories, or the one that was chosen, as its publisher wrote it.
Content {
    id: panel
    readonly property News news: News { model: panel.model }
    property string chosen
    // By its key: when the publisher takes it back or is switched off, it is gone here too.
    readonly property var story: news.stories.find(s => s.key === chosen) ?? null
    line: news.refused || news.line
    onChosenChanged: contentY = 0
    // What is before the person, for the plugin's process, which says it to Nina: "read it to me" is about this story.
    readonly property string before: !visible ? "" : story ? "story/" + story.key : "news"
    onBeforeChanged: look()
    Component.onCompleted: look()
    Component.onDestruction: if (before) model.call("look", {open: false})
    function look() { model.call("look", {open: before !== "", story: story && before ? story.key : ""}) }

    Ask {
        objectName: "feeds.ask.read"
        news: panel.news
        wish: "read"
        visible: panel.story === null && there && panel.news.stories.length > 0
    }

    Button {
        objectName: "feeds.back"
        visible: panel.story !== null
        ghost: true
        text: qsTr("All stories")
        onPressed: panel.chosen = ""
    }
    Heading {
        objectName: "feeds.title"
        visible: panel.story !== null
        text: panel.story?.title ?? ""
    }
    Note {
        objectName: "feeds.publisher"
        visible: panel.story !== null
        text: panel.story ? [panel.story.publisher, panel.news.ago(panel.story.published)].filter(Boolean).join(" · ") : ""
    }
    Text {
        objectName: "feeds.summary"
        visible: panel.story !== null
        text: panel.story ? panel.story.summary || qsTr("The publisher gives no more than the title.") : ""
    }
    Row {
        visible: panel.story !== null && (panel.news.asks.includes("read_story") || panel.news.asks.includes("more"))
        Ask {
            objectName: "feeds.ask.read_story"
            news: panel.news
            wish: "read_story"
            story: panel.story?.key ?? ""
        }
        Ask {
            objectName: "feeds.ask.more"
            news: panel.news
            wish: "more"
            story: panel.story?.key ?? ""
        }
    }

    Empty {
        objectName: "feeds.empty"
        visible: text !== ""
        text: panel.news.empty
    }
    List {
        objectName: "feeds.story"
        visible: panel.story === null
        items: panel.news.items()
        onChosen: key => panel.chosen = key
    }
    Note {
        objectName: "feeds.missing"
        visible: panel.story === null && panel.news.missing !== "" && panel.news.phase === "ready"
        text: qsTr("Could not be read: %1").arg(panel.news.missing)
    }
}
