import QtQuick as Q

// The words of Live's smallest card (.vl): what it is about in bold, then what is so, in two lines at most.
// Never markup: `text` may come from outside.
Q.Item {
    id: line
    property string name
    property string text
    property bool marked: false
    function plain(s) { return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") }
    implicitHeight: both.height
    Q.Text {
        id: both
        width: parent.width
        text: "<b>" + line.plain(line.name) + ":</b> " + line.plain(line.text)
        textFormat: Q.Text.StyledText
        color: Look.text
        style: Q.Text.Raised
        styleColor: Look.shadow
        font.pixelSize: Look.px(14.7)
        lineHeightMode: Q.Text.FixedHeight
        lineHeight: Look.px(19.9)
        wrapMode: Q.Text.Wrap
        maximumLineCount: 2
        elide: Q.Text.ElideRight
        Ground { objectName: line.objectName && line.objectName.replace(/line$/, "ground"); words: both; visible: line.marked }
    }
}
