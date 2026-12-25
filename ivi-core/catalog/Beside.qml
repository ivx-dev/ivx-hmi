import QtQuick as Q

// Two columns, each of elements under each other: a list, and beside it what is open of it. For the face with the room (Full.qml).
Q.Item {
    id: beside
    property alias first: one.data
    default property alias elements: two.data
    property real share: 0.42       // of the width, the first one's
    readonly property real gap: Look.px(18)
    width: parent?.width ?? 0
    implicitHeight: Math.max(one.height, two.height)

    Q.Column {
        id: one
        width: Math.floor((beside.width - beside.gap) * beside.share)
        spacing: Look.px(8)
    }
    Q.Column {
        id: two
        x: one.width + beside.gap
        width: beside.width - x
        spacing: Look.px(8)
    }
}
