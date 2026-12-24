import QtQuick as Q

Q.Rectangle {
    // Behind words of a head that must be read on any picture (Frame.qml): as wide as they are.
    required property Q.Text words
    z: -1
    x: -Look.px(5)
    width: words.contentWidth + Look.px(10)
    height: words.height
    radius: Look.px(6)
    color: Look.tile
}
