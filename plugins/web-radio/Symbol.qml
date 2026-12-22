import QtQuick

// The signs, drawn: no font on the target needs to have them.
Canvas {
    property string kind
    property color color: Look.text
    implicitWidth: 24
    implicitHeight: 24
    onKindChanged: requestPaint()
    onColorChanged: requestPaint()
    onPaint: {
        const c = getContext("2d"), w = width, h = height
        c.reset()
        c.fillStyle = color
        const box = (x, y, bw, bh) => c.fillRect(x * w, y * h, bw * w, bh * h)
        const triangle = (x) => {
            c.beginPath()
            c.moveTo(x * w, 0.15 * h)
            c.lineTo((x + 0.6) * w, 0.5 * h)
            c.lineTo(x * w, 0.85 * h)
            c.fill()
        }
        const dot = (x) => {
            c.beginPath()
            c.arc(x * w, 0.5 * h, 0.1 * w, 0, 2 * Math.PI)
            c.fill()
        }
        switch (kind) {
        case "play": triangle(0.25); break
        case "stop": case "stopped": box(0.22, 0.22, 0.56, 0.56); break
        case "next": triangle(0.12); box(0.74, 0.15, 0.12, 0.7); break
        case "paused": box(0.24, 0.18, 0.18, 0.64); box(0.58, 0.18, 0.18, 0.64); break
        case "playing": box(0.12, 0.45, 0.16, 0.4); box(0.42, 0.15, 0.16, 0.7); box(0.72, 0.35, 0.16, 0.5); break
        case "waiting": case "starting": dot(0.2); dot(0.5); dot(0.8); break
        case "failed": case "away": box(0.42, 0.12, 0.16, 0.5); box(0.42, 0.72, 0.16, 0.16); break
        }
    }
}
