import QtQuick as Q

// On or off, saved with its form.
Q.Item {
    id: control
    property bool on: false
    signal toggled(bool on)
    implicitWidth: Look.touch
    implicitHeight: Look.touch
    opacity: enabled ? 1 : 0.35

    Q.Rectangle {
        anchors.centerIn: parent
        width: 30
        height: 30
        radius: 8
        color: control.on ? Look.accent : Look.quiet
        border.color: control.on ? Look.accent : Look.line
        Symbol {
            anchors.centerIn: parent
            visible: control.on
            kind: "check"
        }
    }
    Q.MouseArea {
        anchors.fill: parent
        onClicked: control.toggled(!control.on)
    }
}
