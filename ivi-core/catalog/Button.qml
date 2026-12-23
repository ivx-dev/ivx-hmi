import QtQuick as Q

// An action: a word, a sign, or both. `ghost` for a second one. `busy` while its call is
// under way: it says so and cannot be pressed.
Q.Rectangle {
    id: button
    property string text
    property string icon
    property bool ghost: false
    property bool busy: false
    signal pressed()

    enabled: !busy
    implicitWidth: text ? inside.width + 36 : Look.touch
    implicitHeight: Look.touch
    radius: height / 2
    color: ghost ? touch.pressed ? Look.pill : Look.quiet : touch.pressed ? Look.pressed : Look.accent
    border.color: ghost ? Look.line : "transparent"
    opacity: enabled || busy ? 1 : 0.35

    Q.Row {
        id: inside
        anchors.centerIn: parent
        spacing: 8
        Symbol {
            visible: button.icon !== "" || button.busy
            anchors.verticalCenter: parent.verticalCenter
            kind: button.busy ? "waiting" : button.icon
        }
        Q.Text {
            visible: button.text !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: button.text
            textFormat: Q.Text.PlainText
            color: Look.text
            font.pixelSize: Look.normal
            font.weight: Q.Font.DemiBold
        }
    }
    Q.MouseArea {
        id: touch
        anchors.fill: parent
        onClicked: button.pressed()
    }
}
