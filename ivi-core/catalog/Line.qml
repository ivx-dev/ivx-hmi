import QtQuick as Q

// Live's line of a small card: what it is about in bold, and what is so, "weather: fog, 4 °C". Never markup.
Q.Item {
    id: line
    property string name
    property string words
    function plain(s) { return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") }
    width: parent?.width ?? 0
    implicitHeight: both.height + Look.px(4)
    Q.Text {
        id: both
        width: parent.width
        text: (line.name ? "<b>" + line.plain(line.name) + ":</b> " : "") + line.plain(line.words)
        textFormat: Q.Text.StyledText
        color: Look.text
        style: Q.Text.Raised
        styleColor: Look.shadow
        font.pixelSize: Look.px(14.7)
        lineHeight: 1.15
        wrapMode: Q.Text.Wrap
        maximumLineCount: 2
        elide: Q.Text.ElideRight
    }
}
