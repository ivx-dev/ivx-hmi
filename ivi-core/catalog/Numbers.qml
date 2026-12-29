import QtQuick as Q

// Numbers alone, beside each other, in equal parts of the width: on Home, what is read at a glance. `marked`: they are not
// the car's own, and get a ground, as a line does.
Q.Row {
    id: numbers
    property var values: []
    property bool marked: false
    readonly property var _pictured: marked ? false : undefined     // on their grounds; else what is around them says (Words.qml)
    width: parent?.width ?? 0
    Q.Repeater {
        model: numbers.values
        Q.Item {
            required property string modelData
            width: numbers.width / numbers.values.length
            height: number.height
            Words {
                id: number
                width: parent.width
                horizontalAlignment: Q.Text.AlignHCenter
                text: parent.modelData
                font.pixelSize: Look.px(26)
                font.weight: Q.Font.DemiBold
                Q.Rectangle {
                    z: -1
                    visible: numbers.marked
                    anchors.centerIn: parent
                    width: number.contentWidth + Look.px(16)
                    height: parent.height
                    radius: Look.px(8)
                    color: Look.tile
                }
            }
        }
    }
}
