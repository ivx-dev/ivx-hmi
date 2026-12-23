pragma Singleton
import QtQuick

// Nina Live's colours and sizes (nina-kiosk ha-ui/www/nina/side.html). `px` is the one scale from
// her page to the car's screen: every size is written as it is there.
QtObject {
    readonly property color background: "#14100e"
    readonly property color text: "#e9ddd3"
    readonly property color muted: "#c9b8aa"
    readonly property color accent: "#d97757"
    readonly property color pill: "#14e9ddd3"  // rgba(233,221,211,.08)
    readonly property real scale: 1.25
    readonly property int gap: px(8)
    function px(size: real): int { return Math.round(size * scale) }
}
