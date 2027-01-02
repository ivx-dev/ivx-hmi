import QtQuick

// The top bar's signs by a plugin's `view.icon`, drawn: no font or picture on the target
// needs to have them. A name that is not here gets the general one.
Canvas {
    property string name
    property color color: Theme.text
    implicitWidth: 22
    implicitHeight: 22
    onNameChanged: requestPaint()
    onColorChanged: requestPaint()
    onPaint: {
        const c = getContext("2d")
        c.reset()
        c.scale(width / 22, height / 22)
        c.strokeStyle = c.fillStyle = color
        c.lineWidth = 2
        c.lineJoin = c.lineCap = "round"
        const line = (...p) => {
            c.beginPath()
            c.moveTo(p[0], p[1])
            for (let i = 2; i < p.length; i += 2) c.lineTo(p[i], p[i + 1])
            c.stroke()
        }
        const ring = (x, y, r) => { c.beginPath(); c.arc(x, y, r, 0, 2 * Math.PI); c.stroke() }
        const dot = (x, y, r) => { c.beginPath(); c.arc(x, y, r, 0, 2 * Math.PI); c.fill() }
        switch (name) {
        case "home": line(2, 11, 11, 3, 20, 11); line(5, 10, 5, 19, 17, 19, 17, 10); break
        case "settings": line(2, 6, 10, 6); line(16, 6, 20, 6); ring(13, 6, 2.6); line(2, 16, 5, 16); line(11, 16, 20, 16); ring(8, 16, 2.6); break
        case "radio": c.strokeRect(2, 8, 18, 11); line(6, 8, 16, 2); ring(7.5, 13.5, 2.5); line(13, 12, 17, 12); line(13, 15.5, 17, 15.5); break
        case "weather": ring(11, 11, 4); for (let a = 0; a < 8; ++a) { const x = Math.cos(a * Math.PI / 4), y = Math.sin(a * Math.PI / 4); line(11 + 7 * x, 11 + 7 * y, 11 + 9 * x, 11 + 9 * y) } break
        case "news": case "feeds": c.strokeRect(3, 3, 16, 16); line(7, 8, 15, 8); line(7, 11.5, 15, 11.5); line(7, 15, 12, 15); break
        case "thermometer": c.beginPath(); c.arc(11, 16, 4, -Math.PI / 4, 5 * Math.PI / 4); c.lineTo(8.2, 5); c.arc(11, 5, 2.8, Math.PI, 0); c.closePath(); c.stroke(); line(11, 9, 11, 15); dot(11, 16, 1.6); break
        case "message": c.beginPath(); c.moveTo(3, 19); c.lineTo(3, 3); c.lineTo(19, 3); c.lineTo(19, 15); c.lineTo(8, 15); c.closePath(); c.stroke(); line(7, 7.5, 15, 7.5); line(7, 11, 12, 11); break
        case "timer": line(5, 2, 17, 2); line(5, 20, 17, 20); line(6, 2, 16, 20); line(16, 2, 6, 20); break
        case "video": c.strokeRect(2, 4, 18, 14); c.beginPath(); c.moveTo(9, 8); c.lineTo(14, 11); c.lineTo(9, 14); c.closePath(); c.fill(); break
        case "agenda": c.strokeRect(2, 4, 18, 15); line(2, 9, 20, 9); line(7, 2, 7, 6); line(15, 2, 15, 6); dot(11, 14, 2); break
        case "calendar": c.strokeRect(2, 4, 18, 15); line(2, 9, 20, 9); line(7, 2, 7, 6); line(15, 2, 15, 6); for (const x of [6, 11, 16]) for (const y of [12.5, 16]) dot(x, y, 1); break
        case "todo": c.strokeRect(3, 3, 16, 16); line(7, 11, 10, 14, 15.5, 8); break
        case "notes": c.beginPath(); c.moveTo(4, 2); c.lineTo(13, 2); c.lineTo(18, 7); c.lineTo(18, 20); c.lineTo(4, 20); c.closePath(); c.stroke(); line(13, 2, 13, 7, 18, 7); line(7, 11, 15, 11); line(7, 15, 13, 15); break
        case "routines": line(3, 5, 15, 5); line(3, 11, 11, 11); line(3, 17, 8, 17); line(12, 16, 15, 19, 20, 12); break
        case "seats": line(6, 3, 8, 13, 16, 13); line(8, 13, 7, 19); line(16, 13, 17, 19); line(9.5, 3, 11, 10, 17, 10); break
        case "doors": c.beginPath(); c.moveTo(3, 20); c.lineTo(3, 10); c.lineTo(9, 3); c.lineTo(19, 3); c.lineTo(19, 20); c.closePath(); c.stroke(); line(3, 11, 19, 11); line(14, 14, 17, 14); break
        case "charging": c.strokeRect(2, 6, 16, 11); line(20, 10, 20, 13); c.beginPath(); c.moveTo(11, 7.5); c.lineTo(7, 12); c.lineTo(10, 12); c.lineTo(9, 15.5); c.lineTo(13, 11); c.lineTo(10, 11); c.closePath(); c.fill(); break
        case "navigation": c.beginPath(); c.moveTo(19, 3); c.lineTo(12, 19); c.lineTo(10, 12); c.lineTo(3, 10); c.closePath(); c.stroke(); break
        case "car": line(4.5, 10.5, 6.5, 4.5, 15.5, 4.5, 17.5, 10.5); c.strokeRect(2.5, 10.5, 17, 6); line(5.5, 17, 5.5, 19); line(16.5, 17, 16.5, 19); dot(6.5, 13.5, 1.2); dot(15.5, 13.5, 1.2); break
        case "mirrored": line(10, 17, 2, 17, 2, 4, 20, 4, 20, 7); c.strokeRect(13.5, 10, 6, 9.5); break     // a phone and the car's screen
        case "person": ring(11, 7, 4); c.beginPath(); c.arc(11, 21, 8, 1.12 * Math.PI, 1.88 * Math.PI); c.stroke(); break
        case "book":line(11, 6, 11, 19); line(11, 6, 8, 4, 2, 4, 2, 17, 8, 17, 11, 19, 14, 17, 20, 17, 20, 4, 14, 4, 11, 6); break
        case "wrench": line(9, 13, 3.5, 18.5); c.beginPath(); c.arc(14, 8, 5.5, -0.25 * Math.PI + 0.55, 1.75 * Math.PI - 0.55); c.stroke(); line(17.9, 7, 14, 8, 15, 4.1); break
        case "wifi": for (const r of [12, 8, 4]) { c.beginPath(); c.arc(11, 17, r, 1.25 * Math.PI, 1.75 * Math.PI); c.stroke() } dot(11, 17, 1.6); break
        case "back": line(14, 4, 7, 11, 14, 18); break
        case "left": line(4, 4, 4, 18); line(18, 11, 9, 11); line(13, 6.5, 8.5, 11, 13, 15.5); break
        case "right": line(18, 4, 18, 18); line(4, 11, 13, 11); line(9, 6.5, 13.5, 11, 9, 15.5); break
        case "phone":  // the handset of the catalog's Symbol, on its field of 24
            c.scale(22 / 24, 22 / 24); c.lineWidth = 2 * 24 / 22
            c.path = "M5 4h3l2 5-2.5 1.5a11 11 0 0 0 6 6L15 14l5 2v3a2 2 0 0 1-2 2A16 16 0 0 1 3 6a2 2 0 0 1 2-2z"; c.stroke(); break
        default: for (const x of [6, 16]) for (const y of [6, 16]) dot(x, y, 3)
        }
    }
}
