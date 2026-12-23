import QtQuick as Q

// A line of a form: its label, then its controls beside each other.
Q.Item {
    id: row
    property string label
    default property alias items: held.data
    width: parent?.width ?? 0
    implicitHeight: Math.max(name.visible ? name.implicitHeight : 0, held.height)

    Text {
        id: name
        visible: row.label !== ""
        width: Math.min(Look.px(110), row.width * 0.35)
        text: row.label
        color: Look.second
        anchors.verticalCenter: parent.verticalCenter
    }
    Q.Row {
        id: held
        // What is left for a text beside the controls.
        readonly property real room: width
        x: name.visible ? name.width + Look.px(10) : 0
        width: row.width - x
        spacing: Look.px(10)
        onPositioningComplete: children.forEach(c => c.y = (height - c.height) / 2)
    }
}
