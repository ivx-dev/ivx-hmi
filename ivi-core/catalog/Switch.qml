import QtQuick as Q

// On or off, at once. It shows what is (`on`), not what was asked: whoever takes `toggled` sets it.
Q.Item {
    id: control
    property bool on: false
    signal toggled(bool on)
    implicitWidth: 64
    implicitHeight: Look.touch
    opacity: enabled ? 1 : 0.35

    Q.Rectangle {
        anchors.centerIn: parent
        width: 56
        height: 32
        radius: 16
        color: control.on ? Look.accent : Look.line
        Q.Rectangle {
            x: control.on ? parent.width - width - 5 : 5
            anchors.verticalCenter: parent.verticalCenter
            width: 22
            height: 22
            radius: 11
            color: Look.text
        }
    }
    Q.MouseArea {
        anchors.fill: parent
        onClicked: control.toggled(!control.on)
    }
}
