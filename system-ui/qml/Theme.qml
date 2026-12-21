pragma Singleton
import QtQuick

// Prototype palette, after the concept image. IVX.Theme replaces it later.
QtObject {
    readonly property color background: "#0b0d10"
    readonly property color surface: "#16191e"
    readonly property color raised: "#1e2228"
    readonly property color line: "#2a2f37"
    readonly property color text: "#f2f2f2"
    readonly property color muted: "#8a9099"
    readonly property color accent: "#f07a3a"
    readonly property int radius: 14
    readonly property int gap: 10
}
