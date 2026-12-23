import QtQuick as Q

// A line: a label, if it has one, then its elements beside each other.
Q.Item {
    id: row
    property string label
    default property alias items: held.data
    width: parent?.width ?? 0
    implicitHeight: Math.max(name.visible ? name.implicitHeight : 0, held.height)

    Text {
        id: name
        visible: row.label !== ""
        width: Math.min(190, row.width * 0.35)
        text: row.label
        anchors.verticalCenter: parent.verticalCenter
    }
    Q.Row {
        id: held
        // What is left for a text beside the controls.
        readonly property real room: width
        x: name.visible ? name.width + 10 : 0
        width: row.width - x
        spacing: 10
        onPositioningComplete: children.forEach(c => c.y = (height - c.height) / 2)
    }
}
