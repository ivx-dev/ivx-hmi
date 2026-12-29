import QtQuick as Q

// A caution: what is wrong, and what the person can do. On a ground of its own, which Live's has not: "this is not a
// real forecast" must be read on any picture.
Text {
    _pictured: false
    _ink: Look.warn
    font.pixelSize: Look.px(12.8)
    maximumLineCount: 2
    leftPadding: Look.px(8)
    rightPadding: leftPadding
    topPadding: Look.px(3)
    bottomPadding: topPadding
    Q.Rectangle {
        z: -1
        anchors.fill: parent
        radius: Look.px(8)
        color: Look.tile
    }
}
