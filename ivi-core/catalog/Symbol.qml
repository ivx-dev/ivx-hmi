import QtQuick

// The signs, drawn: no font on the target needs to have them. An unknown word is `app`.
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
        c.strokeStyle = color
        c.lineWidth = 0.09 * w
        c.lineCap = "round"
        const box = (x, y, bw, bh) => c.fillRect(x * w, y * h, bw * w, bh * h)
        const path = (points, close) => {
            c.beginPath()
            points.forEach(([x, y], i) => i ? c.lineTo(x * w, y * h) : c.moveTo(x * w, y * h))
            if (close) c.fill()
            else c.stroke()
        }
        const disc = (x, y, r, from, to) => {
            c.beginPath()
            c.arc(x * w, y * h, r * w, from ?? 0, to ?? 2 * Math.PI)
        }
        const signs = {
            play: () => path([[0.25, 0.15], [0.85, 0.5], [0.25, 0.85]], true),
            stop: () => box(0.22, 0.22, 0.56, 0.56),
            next: () => { path([[0.12, 0.15], [0.72, 0.5], [0.12, 0.85]], true); box(0.74, 0.15, 0.12, 0.7) },
            pause: () => { box(0.24, 0.18, 0.18, 0.64); box(0.58, 0.18, 0.18, 0.64) },
            waiting: () => [0.2, 0.5, 0.8].forEach(x => { disc(x, 0.5, 0.1); c.fill() }),
            close: () => { path([[0.22, 0.22], [0.78, 0.78]]); path([[0.78, 0.22], [0.22, 0.78]]) },
            check: () => path([[0.18, 0.52], [0.42, 0.76], [0.84, 0.26]]),
            settings: () => [0.25, 0.5, 0.75].forEach((y, i) => { path([[0.12, y], [0.88, y]]); disc([0.34, 0.66, 0.42][i], y, 0.11); c.fill() }),
            radio: () => { c.strokeRect(0.12 * w, 0.38 * h, 0.76 * w, 0.48 * h); path([[0.2, 0.38], [0.74, 0.1]]); disc(0.34, 0.62, 0.11); c.fill(); path([[0.58, 0.54], [0.76, 0.54]]); path([[0.58, 0.7], [0.76, 0.7]]) },
            weather: () => { disc(0.36, 0.6, 0.2); c.fill(); disc(0.56, 0.48, 0.24); c.fill(); disc(0.74, 0.62, 0.18); c.fill(); box(0.36, 0.6, 0.38, 0.2) },
            feeds: () => { box(0.16, 0.18, 0.68, 0.13); box(0.16, 0.44, 0.68, 0.09); box(0.16, 0.61, 0.68, 0.09); box(0.16, 0.78, 0.44, 0.09) },
            app: () => [0.18, 0.56].forEach(x => [0.18, 0.56].forEach(y => box(x, y, 0.27, 0.27)))
        };
        (signs[kind] ?? signs.app)()
    }
}
