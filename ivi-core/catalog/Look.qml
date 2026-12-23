pragma Singleton
import QtQuick

// Nina Live's sheet (nina-kiosk nina-ui.js), at the car's sizes. Only the catalog reads it.
QtObject {
    readonly property color ground: "#14100e"
    readonly property color accent: "#d97757"
    readonly property color pressed: "#f0a37f"
    readonly property color text: "#ffffff"
    readonly property color second: "#c7ffffff"
    readonly property color note: "#a6ffffff"
    readonly property color warn: "#f0b08a"
    readonly property color good: "#5d8a5b"
    readonly property color quiet: "#66000000"
    readonly property color line: "#40ffffff"
    readonly property color faint: "#1affffff"
    readonly property color pill: "#2effffff"
    readonly property int gap: 6
    readonly property int touch: 50     // the least height of what a finger meets
    readonly property int small: 14
    readonly property int normal: 16
    readonly property int large: 19
}
