import QtQuick as Q

// A value on a scale. It follows the finger; `moved` comes once, when the finger is lifted.
Q.Item {
    id: slider
    property real value: 0
    property real from: 0
    property real to: 1
    property real step: 0       // 0: none in particular
    property string unit
    signal moved(real value)
    readonly property real shown: touch.pressed ? at(touch.mouseX) : value

    function at(x) {
        const part = Math.max(0, Math.min(1, (x - rail.x) / rail.width))
        const raw = from + part * (to - from)
        return Math.min(to, step > 0 ? from + Math.round((raw - from) / step) * step : raw)
    }
    implicitWidth: Math.min(Look.px(300), parent?.room ?? Look.px(300))
    implicitHeight: Look.px(35)
    opacity: enabled ? 1 : Look.off

    Q.Rectangle {
        id: rail
        x: knob.width / 2
        width: words.x - knob.width - Look.px(4)
        height: Look.px(5)
        radius: height / 2
        anchors.verticalCenter: parent.verticalCenter
        color: Look.line
        Q.Rectangle {
            width: knob.x + knob.width / 2
            height: parent.height
            radius: parent.radius
            color: Look.accent
        }
        Q.Rectangle {
            id: knob
            x: (slider.to > slider.from ? (slider.shown - slider.from) / (slider.to - slider.from) : 0) * rail.width - width / 2
            anchors.verticalCenter: parent.verticalCenter
            width: Look.px(16)
            height: width
            radius: width / 2
            color: Look.accent
        }
    }
    Words {
        id: words
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: Look.px(62)
        text: Number(slider.shown.toFixed(2)) + (slider.unit ? " " + slider.unit : "")
        font.pixelSize: Look.px(16)
        elide: Q.Text.ElideRight
    }
    Q.MouseArea {
        id: touch
        anchors { fill: parent; rightMargin: words.width }
        preventStealing: true
        onReleased: slider.moved(slider.at(mouseX))
    }
}
