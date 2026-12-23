import QtQuick

// A round button: disabled it is dim, and while its call is under way it says so.
Rectangle {
    id: control
    property string kind
    property bool busy: false
    property bool strong: false
    signal pressed()

    implicitWidth: 56
    implicitHeight: 56
    radius: height / 2
    color: strong ? Look.accent : touch.pressed ? Look.line : Look.raised
    border.color: Look.line
    opacity: enabled || busy ? 1 : 0.35

    Symbol {
        anchors.centerIn: parent
        width: 26
        height: 26
        kind: control.busy ? "waiting" : control.kind
        color: control.strong ? Look.ink : Look.text
    }
    MouseArea {
        id: touch
        anchors.fill: parent
        onClicked: control.pressed()
    }
}
