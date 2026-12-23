import QtQuick

// A Home region a feature card is attached to (by objectName, from C++).
// Empty, it says which region it is and that no feature fills it.
Rectangle {
    property string label
    readonly property bool occupied: children.length > 1

    color: Theme.surface
    radius: Theme.radius
    clip: true

    Text {
        visible: !parent.occupied
        anchors.centerIn: parent
        horizontalAlignment: Text.AlignHCenter
        text: parent.label ? parent.label + "\n" + qsTr("no feature") : ""
        color: Theme.muted
        opacity: 0.6
        font.pixelSize: 13
    }
}
