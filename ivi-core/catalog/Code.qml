import QtQuick as Q

// A code to scan. `rows`: its squares, a text of 0 and 1 for each row, without the margin.
Q.Canvas {
    property var rows: []
    implicitWidth: Look.px(144)
    implicitHeight: Look.px(144)
    visible: rows.length > 0
    onRowsChanged: requestPaint()
    onPaint: {
        const c = getContext("2d"), n = rows.length + 8, d = Math.floor(width / n), at = Math.floor((width - d * n) / 2) + 4 * d
        c.fillStyle = String(Look.codeLight)
        c.fillRect(0, 0, width, height)
        c.fillStyle = String(Look.codeDark)
        rows.forEach((row, y) => [...row].forEach((bit, x) => { if (bit === "1") c.fillRect(at + x * d, at + y * d, d, d) }))
    }
}
