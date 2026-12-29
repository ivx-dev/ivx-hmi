import QtQuick as Q

// An action. With a word: Live's pill. With a sign alone: her round one, as in the radio's controls. `ghost` for all
// but the main one. `busy` while its call is under way: it says so and cannot be pressed.
Q.Rectangle {
    id: button
    property string text
    property string icon
    property bool ghost: false
    property bool busy: false
    readonly property bool _pictured: false     // a fill of its own (Words.qml)
    signal pressed()
    function use() { pressed() }    // the settings page's dial, as a finger

    enabled: !busy
    implicitWidth: text ? inside.width + Look.px(32) : Look.px(44)
    implicitHeight: text ? Look.px(35) : Look.px(44)
    radius: height / 2
    color: ghost ? touch.pressed ? Look.accent : Look.quiet : touch.pressed ? Look.pressed : text ? Look.accent : Look.play
    opacity: enabled || busy ? 1 : Look.off

    Q.Row {
        id: inside
        anchors.centerIn: parent
        spacing: Look.px(6)
        Symbol {
            visible: button.icon !== "" || button.busy
            anchors.verticalCenter: parent.verticalCenter
            kind: button.busy ? "waiting" : button.icon
            color: !button.ghost || touch.pressed ? Look.accentText : Look.text    // on the accent its own colour
        }
        Words {
            visible: button.text !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: button.text
            _ink: !button.ghost || touch.pressed ? Look.accentText : Look.text    // on the accent its own colour
            font.pixelSize: Look.px(16)
        }
    }
    Q.MouseArea {
        id: touch
        anchors.fill: parent
        onClicked: button.use()
    }
}
