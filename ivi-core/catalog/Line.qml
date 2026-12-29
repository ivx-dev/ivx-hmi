import QtQuick as Q

// The words of Live's smallest card (.vl): what it is about in bold, then what is so, in two lines at most.
// Never markup: `text` may come from outside.
Q.Item {
    id: line
    property string name
    property string text
    property bool marked: false
    readonly property var _pictured: marked ? false : undefined     // on its ground; else what is around it says (Words.qml)
    implicitHeight: both.height
    Ground { objectName: line.objectName && line.objectName.replace(/line$/, "ground"); words: both; visible: line.marked }     // under the name too
    // The name is a text of its own and the first line begins behind it: `<b>` would be 700, which Qt draws of a font with all its
    // weights in one file by thickening the bold once more.
    Words {
        id: first
        text: line.name + ": "
        font.pixelSize: Look.px(14.7)
        font.weight: Q.Font.DemiBold
        lineHeightMode: Q.Text.FixedHeight
        lineHeight: Look.px(19.9)
        // Lines that a handler lays out Qt puts at the top of their height, others in its middle: so this one has a handler as the one
        // behind it, and both stand on one baseline.
        onLineLaidOut: at => {}
    }
    Words {
        id: both
        width: parent.width
        text: line.text
        font.pixelSize: Look.px(14.7)
        lineHeightMode: Q.Text.FixedHeight
        lineHeight: Look.px(19.9)
        wrapMode: Q.Text.Wrap
        maximumLineCount: 2
        elide: Q.Text.ElideRight
        readonly property real indent: Math.min(first.implicitWidth, width)
        onIndentChanged: forceLayout()
        onLineLaidOut: at => {
            if (at.number > 0) return
            at.x = indent
            at.width = Math.max(1, width - indent)
        }
    }
}
