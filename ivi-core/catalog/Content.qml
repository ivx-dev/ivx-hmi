import QtQuick as Q

// The root of a plugin's panel: elements under each other. The ground, the icon, the title and
// the line under it are IVI Core's (Frame.qml); so is what is said while the plugin is not there.
Q.Flickable {
    id: content
    required property Q.QtObject model
    property string line            // what is so now, in a few words: it stands under the title
    property bool standIn: false    // what `line` says is not the car's own: it gets a ground, to be read on any picture
    property bool beside: false     // of a compact card: its elements stand at the end of the line and not under it
    default property alias elements: column.data

    readonly property real across: column.implicitWidth
    clip: true
    contentWidth: width
    contentHeight: column.height
    boundsBehavior: Q.Flickable.StopAtBounds
    interactive: contentHeight > height + 1

    Q.Column {
        id: column
        width: content.width - (content.interactive ? Look.px(12) : 0)
        spacing: Look.px(8)
    }
    Q.Rectangle {
        parent: content
        anchors.right: parent.right
        visible: content.interactive
        width: Look.px(6)
        radius: Look.px(3)
        color: Look.pill
        height: Math.max(Look.px(24), content.height * content.visibleArea.heightRatio)
        y: content.height * content.visibleArea.yPosition
    }
}
