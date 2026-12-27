// BarButton: a round button of her top bar (nina-card.js .toggles button): an icon or a word; on: lit
import QtQuick
import QtQuick.Controls.Basic

Button {
    id: b
    property string glyph: ""
    property string label: ""
    property bool on: false
    implicitHeight: 34
    implicitWidth: label ? Math.max(34, t.implicitWidth + 22) : 34
    padding: 0
    focusPolicy: Qt.StrongFocus
    // a key held is one press: its autorepeat (~30 a second) toggled her microphone on and off for as long as Return was
    // held, and left it where it stopped (her log, 27 December 2026: 60 flips in 2 s, the microphone off)
    function key(e) { if (!e.isAutoRepeat) clicked(); }
    Keys.onReturnPressed: (e) => key(e)
    Keys.onEnterPressed: (e) => key(e)
    background: Rectangle {
        radius: 17
        color: b.down ? Theme.press : b.on ? Theme.accent : Qt.rgba(0, 0, 0, 0.35)
        border.color: Qt.rgba(1, 1, 1, 0.22)
        FocusRing { r: 17 }
    }
    contentItem: Item {
        Image { visible: !!b.glyph; anchors.centerIn: parent; source: b.glyph ? "image://icon/" + b.glyph : ""; sourceSize: Qt.size(18, 18) }
        Label { id: t; visible: !!b.label; anchors.centerIn: parent; text: b.label; color: Theme.text; font.pixelSize: Theme.font * 0.9 }
    }
}
