import QtQuick as Q

// Live's one short line on a warm ground, under the controls: what went wrong with what was asked.
Q.Rectangle {
    id: trouble
    property string text
    readonly property bool _pictured: false     // a fill of its own (Words.qml)
    width: parent?.width ?? 0
    implicitHeight: words.implicitHeight + Look.px(12)
    radius: Look.px(10)
    color: Look.trouble
    Words {
        id: words
        anchors { left: parent.left; right: parent.right; margins: Look.px(10); verticalCenter: parent.verticalCenter }
        text: trouble.text
        _ink: Look.accentText
        font.pixelSize: Look.px(14.4)
        font.weight: Q.Font.DemiBold     // on red, 4.29:1
        elide: Q.Text.ElideRight
    }
}
