import QtQuick

// For a bench with a mouse (IVX_POINTER=1; a car has none): what two fingers do to a window, as two arrows in its lower
// left corner. One that can do nothing now is dim, and takes no press.
Row {
    id: arrows
    required property QtObject host
    required property string who        // left | middle | nina: the window that they are of
    readonly property int outward: who === "nina" ? -1 : 1     // where larger is: she stands at the right edge
    readonly property var can: host.sizes[who] ?? {}
    visible: host.pointer && can.shown === true
    spacing: Theme.px(4)

    component Arrow: Rectangle {
        required property int by
        readonly property bool larger: by === arrows.outward
        readonly property string way: by < 0 ? "left" : "right"
        objectName: arrows.objectName.replace("arrows", larger ? "larger" : "smaller")
        width: Theme.px(38)             // a finger's
        height: width
        radius: width / 2
        color: touch.pressed && able ? Theme.accent : "#b3000000"
        opacity: able ? 1 : 0.35
        readonly property bool able: arrows.can[way] === true
        Icon {
            anchors.centerIn: parent
            width: Theme.px(18)
            height: width
            name: parent.by < 0 ? "left" : "right"
        }
        MouseArea { id: touch; anchors.fill: parent; onClicked: arrows.host.step(arrows.who, parent.way) }
    }
    Arrow { by: -1 }
    Arrow { by: 1 }
}
