import QtQuick as Q

// Words beside a control, or a line of their own. Never markup: they may come from outside.
Words {
    width: Math.min(implicitWidth, parent ? (parent.room ?? parent.width) - x : implicitWidth)
    font.pixelSize: Look.px(14.7)
    wrapMode: Q.Text.Wrap
    maximumLineCount: 6
    elide: Q.Text.ElideRight
}
