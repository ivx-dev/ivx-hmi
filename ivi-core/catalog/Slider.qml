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
        const part = Math.max(0, Math.min(1, (x - 12) / (rail.width)))
        const raw = from + part * (to - from)
        return Math.min(to, step > 0 ? from + Math.round((raw - from) / step) * step : raw)
    }
    implicitWidth: Math.min(380, parent?.room ?? 380)
    implicitHeight: Look.touch
    opacity: enabled ? 1 : 0.35

    Q.Rectangle {
        id: rail
        x: 12
        width: parent.width - 124
        height: 8
        radius: 4
        anchors.verticalCenter: parent.verticalCenter
        color: Look.line
        Q.Rectangle {
            width: knob.x + knob.width / 2
            height: parent.height
            radius: 4
            color: Look.accent
        }
        Q.Rectangle {
            id: knob
            x: (slider.to > slider.from ? (slider.shown - slider.from) / (slider.to - slider.from) : 0) * rail.width - width / 2
            anchors.verticalCenter: parent.verticalCenter
            width: 26
            height: 26
            radius: 13
            color: Look.text
        }
    }
    Q.Text {
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: 96
        text: Number(slider.shown.toFixed(2)) + (slider.unit ? " " + slider.unit : "")
        textFormat: Q.Text.PlainText
        color: Look.text
        font.pixelSize: Look.normal
        elide: Q.Text.ElideRight
    }
    Q.MouseArea {
        id: touch
        anchors { fill: parent; rightMargin: 100 }
        preventStealing: true
        onReleased: slider.moved(slider.at(mouseX))
    }
}
