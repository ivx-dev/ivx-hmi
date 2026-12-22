pragma Singleton
import QtQuick

// The System UI's prototype palette (system-ui/qml/Theme.qml), which a view cannot import.
QtObject {
    readonly property color raised: "#1e2228"
    readonly property color line: "#2a2f37"
    readonly property color text: "#f2f2f2"
    readonly property color muted: "#8a9099"
    readonly property color accent: "#f07a3a"
    readonly property color ink: "#0b0d10"
    readonly property color wrong: "#ffb4a2"
}
