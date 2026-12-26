pragma Singleton
import QtQuick

// Nina Live's look, with her own numbers: nina-kiosk ha-ui/www/nina, nina-ui.js (CSS), nina-domain-card.js (css)
// and side.html. A size here or in an element is Live's, in her pixels, through px(). Only the catalog reads it.
QtObject {
    property real scale: 1.25                   // all of Live's sizes in the car, a finger's; the one place for it
    function px(live) { return Math.round(live * scale) }

    readonly property color ground: "#14100e"
    readonly property color accent: "#d97757"
    readonly property color play: "#d9714e"                     // .mbtns .play
    readonly property color pressed: "#f0a37f"
    readonly property color text: "#ffffff"
    readonly property color shadow: Qt.rgba(0, 0, 0, 0.65)      // ha-card *, text-shadow
    readonly property color second: Qt.rgba(1, 1, 1, 0.8)       // .sub, .row label, .what div
    readonly property color note: Qt.rgba(1, 1, 1, 0.65)        // .note, .item .when
    readonly property color warn: "#f0b08a"                     // .warn
    readonly property color trouble: Qt.rgba(160 / 255, 60 / 255, 30 / 255, 0.78)   // .rwarn
    readonly property color good: "#5d8a5b"                     // .pill.ok
    readonly property color disc: Qt.rgba(0, 0, 0, 0.38)        // .icon, .fold
    readonly property color quiet: Qt.rgba(0, 0, 0, 0.45)       // .mbtns button, button.ghost
    readonly property color field: Qt.rgba(0, 0, 0, 0.4)        // input
    readonly property color line: Qt.rgba(1, 1, 1, 0.25)        // input's border, a switch that is off
    readonly property color faint: Qt.rgba(1, 1, 1, 0.1)        // .item's border
    readonly property color pill: Qt.rgba(1, 1, 1, 0.18)        // .pill, the scrollbar
    readonly property color tile: Qt.rgba(20 / 255, 16 / 255, 14 / 255, 0.62)       // .stations .st
    readonly property color tileLine: Qt.rgba(233 / 255, 221 / 255, 211 / 255, 0.12)
    readonly property color tileOn: Qt.rgba(217 / 255, 119 / 255, 87 / 255, 0.85)
    // The frame of a small card on Home, as Climate's own has it: not through px(), so that all of them are the same.
    readonly property real cardRadius: 14
    readonly property color cardLine: Qt.rgba(233 / 255, 221 / 255, 211 / 255, 0.18)
    readonly property real off: 0.5         // what cannot be pressed
}
