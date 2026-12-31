import QtQml
import IVX.Catalog

// A button that asks Nina something of what is shown: her sign, and its words. While she does it, it stops her. What a press means is
// the plugin's process's to say: it gets the button's name and the story's key.
Button {
    required property News news
    required property string wish       // read, read_story, more
    property string story               // its key; empty: the news
    readonly property bool there: news.asks.includes(wish)
    readonly property bool on: there && news.doing === wish && news.doingWith === story
    visible: there
    ghost: true
    icon: on ? "stop" : "nina"
    text: on ? qsTr("Stop") : wish === "more" ? qsTr("Tell me more") : qsTr("Read aloud")
    onPressed: news.model.call("ask", {wish: wish, story: story})
}
