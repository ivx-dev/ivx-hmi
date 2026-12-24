import QtQuick as Q

// Where a finger opens something. A finger that went elsewhere before it left was a drag, and opens nothing: a list or a page
// takes only the drag along which it scrolls.
Q.MouseArea {
    id: area
    property point at
    signal tapped()
    onPressed: mouse => at = Qt.point(mouse.x, mouse.y)
    onClicked: mouse => { if (Math.hypot(mouse.x - at.x, mouse.y - at.y) < Look.px(16)) area.tapped() }
}
