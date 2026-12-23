import QtQuick as Q

// Words beside a control, or a line of their own. Never markup: they may come from outside.
Q.Text {
    width: Math.min(implicitWidth, parent ? (parent.room ?? parent.width) - x : implicitWidth)
    textFormat: Q.Text.PlainText
    color: Look.second
    font.pixelSize: Look.normal
    wrapMode: Q.Text.Wrap
    maximumLineCount: 6
    elide: Q.Text.ElideRight
}
