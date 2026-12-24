import QtQuick as Q

// On or off, at once. It shows what is (`on`), not what was asked: whoever takes `toggled` sets it.
Q.Item {
    id: control
    property bool on: false
    signal toggled(bool on)
    function use() { toggled(!on) }
    implicitWidth: Look.px(38)
    implicitHeight: Look.px(35)     // what a finger meets; the switch itself is 22
    opacity: enabled ? 1 : Look.off

    Q.Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: Look.px(22)
        radius: height / 2
        color: control.on ? Look.accent : Look.line
        Q.Rectangle {
            x: (control.on ? Look.px(27) : Look.px(11)) - radius
            anchors.verticalCenter: parent.verticalCenter
            width: Look.px(15)
            height: width
            radius: width / 2
            color: Look.text
            Q.Behavior on x { Q.NumberAnimation { duration: 300 } }
        }
    }
    Q.MouseArea {
        anchors.fill: parent
        onClicked: control.use()
    }
}
