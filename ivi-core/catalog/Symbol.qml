import QtQuick

// The signs of Nina Live, as she has them (nina-shim.js by their mdi names, nina-domain-card.js for the player's):
// lines of 2 on a field of 24, round ends. No font on the target needs to have them. An unknown word is `app`.
Canvas {
    property string kind
    property color color: Look.text
    implicitWidth: Look.px(20)
    implicitHeight: implicitWidth
    onKindChanged: requestPaint()
    onColorChanged: requestPaint()

    function round(x, y, r) { return `M${x - r} ${y}a${r} ${r} 0 1 0 ${2 * r} 0a${r} ${r} 0 1 0 ${-2 * r} 0z` }
    function box(x, y, w, h, r) {
        const c = `a${r} ${r} 0 0 1 `
        return `M${x + r} ${y}h${w - 2 * r}${c}${r} ${r}v${h - 2 * r}${c}${-r} ${r}h${2 * r - w}${c}${-r} ${-r}v${2 * r - h}${c}${r} ${-r}z`
    }
    readonly property string handset: "M5 4h3l2 5-2.5 1.5a11 11 0 0 0 6 6L15 14l5 2v3a2 2 0 0 1-2 2A16 16 0 0 1 3 6a2 2 0 0 1 2-2z"
    readonly property string microphone: box(9, 3, 6, 11, 3) + "M5.5 11a6.5 6.5 0 0 0 13 0M12 17.5V21M8.5 21h7"
    // [the lines, what is filled as well]
    readonly property var signs: ({
        play: ["", "M7 5l12 7-12 7z"],
        pause: ["", box(6, 5, 4, 14, 1) + box(14, 5, 4, 14, 1)],
        stop: ["", box(6, 6, 12, 12, 1)],
        previous: ["M6 5v14", "M19 5l-10 7 10 7z"],
        next: ["M18 5v14", "M5 5l10 7-10 7z"],
        waiting: ["", round(5, 12, 1) + round(12, 12, 1) + round(19, 12, 1)],
        close: ["M6 6l12 12M18 6l-12 12", ""],
        fold: ["M5 5v14M18 6l-6 6 6 6", ""],       // toward the edge
        check: ["M5 12.5l4.5 4.5L19 7.5", ""],
        settings: ["M4 7h9M17 7h3M4 17h3M11 17h9" + round(15, 7, 2) + round(9, 17, 2), ""],
        radio: [box(3, 8, 18, 12, 2) + "M7 8l10-4" + round(8, 14, 2.5) + "M14 12h4M14 16h4", ""],
        weather: [round(9, 8, 3) + "M9 2v1.5M3 8h1.5M4.8 3.8l1 1M13.2 3.8l-1 1M7 19h10a3.5 3.5 0 0 0 0-7 5 5 0 0 0-9.6 1.5A2.8 2.8 0 0 0 7 19z", ""],
        video: ["M6.5 5h11a4 4 0 0 1 4 4v6a4 4 0 0 1-4 4h-11a4 4 0 0 1-4-4V9a4 4 0 0 1 4-4zM10 9l5 3-5 3z", ""],
        feeds: [box(3, 4, 18, 16, 2) + "M7 8.5h10M7 12h10M7 15.5h6", ""],
        thermometer: ["M10 14V5a2 2 0 0 1 4 0v9a4 4 0 1 1-4 0zM12 9v7", ""],
        message: ["M6 4h12a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H9l-5 4V6a2 2 0 0 1 2-2zM8 9h8M8 13h5", ""],
        timer: ["M6 3h12M6 21h12M7 3c0 5 10 5 10 9s-10 4-10 9M17 3c0 5-10 5-10 9s10 4 10 9", ""],
        routines: ["M4 6h12M4 11h12M4 16h6M13 17l3 3 5-6", ""],
        agenda: [box(3, 5, 18, 16, 2) + "M3 10h18M8 3v4M16 3v4M12 18.5l-2.6-2.5a1.6 1.6 0 0 1 2.6-1.9 1.6 1.6 0 0 1 2.6 1.9z", ""],
        book: ["M12 7v13M12 7C10 5 7 4.5 3 4.5V18c4 0 7 .5 9 2 2-1.5 5-2 9-2V4.5c-4 0-7 .5-9 2.5", ""],
        wrench: ["M14.7 6.3a1 1 0 0 0 0 1.4l1.6 1.6a1 1 0 0 0 1.4 0l3.8-3.8a6 6 0 0 1-7.9 7.9L6.7 20.3a2.1 2.1 0 0 1-3-3l6.9-6.9a6 6 0 0 1 7.9-7.9z", ""],
        handset: [handset, ""],
        phone: [handset, ""],                   // the phone plugin's view.icon
        hang_up: ["M2.5 15.5c0-2 .8-3.3 2.6-4.3 3.9-2.2 9.9-2.2 13.8 0 1.8 1 2.6 2.3 2.6 4.3v1a1 1 0 0 1-1 1h-3.3a1 1 0 0 1-1-.9l-.2-2.2c-2.5-.9-5.5-.9-8 0l-.2 2.2a1 1 0 0 1-1 .9H3.5a1 1 0 0 1-1-1z", ""],
        microphone: [microphone, ""],
        microphone_off: [microphone + "M4 4l16 16", ""],
        keypad: ["", [4, 9, 14].map(y => [6.5, 12, 17.5].map(x => round(x, y, 0.6)).join("")).join("") + round(12, 19, 0.6)],
        navigation: ["M20.5 3.5L13 20.5l-2-7.5-7.5-2z", ""],
        car: ["M5 11.5L7 5h10l2 6.5" + box(3, 11.5, 18, 6.5, 1.5) + "M6 18v2.5M18 18v2.5", round(7.5, 14.8, 0.4) + round(16.5, 14.8, 0.4)],
        mirrored: ["M12 18H4a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2h16a2 2 0 0 1 2 2v2" + box(15, 11, 6.5, 10, 1.5), ""],    // a phone and the car's screen
        // Wi-Fi: the arcs that a signal of that strength reaches, from the dot up; `wifi` is all of them
        wifi: ["M2.5 9a14 14 0 0 1 19 0M5.5 12.5a9.5 9.5 0 0 1 13 0M8.8 16a5 5 0 0 1 6.4 0", round(12, 19.5, 1.4)],
        wifi1: ["", round(12, 19.5, 1.4)],
        wifi2: ["M8.8 16a5 5 0 0 1 6.4 0", round(12, 19.5, 1.4)],
        wifi3: ["M5.5 12.5a9.5 9.5 0 0 1 13 0M8.8 16a5 5 0 0 1 6.4 0", round(12, 19.5, 1.4)],
        wifi4: ["M2.5 9a14 14 0 0 1 19 0M5.5 12.5a9.5 9.5 0 0 1 13 0M8.8 16a5 5 0 0 1 6.4 0", round(12, 19.5, 1.4)],
        lock: ["M8 11V8a4 4 0 0 1 8 0v3", box(5, 11, 14, 10, 2)],
        eye: ["M2.5 12C5 7 8.5 5.5 12 5.5S19 7 21.5 12C19 17 15.5 18.5 12 18.5S5 17 2.5 12z", round(12, 12, 3)],
        eye_off: ["M2.5 12C5 7 8.5 5.5 12 5.5S19 7 21.5 12C19 17 15.5 18.5 12 18.5S5 17 2.5 12zM4 4l16 16", ""],
        nina: [round(12, 12, 8), round(12, 12, 3)],     // her orb with its ring: a press that asks something of her
        app: [round(12, 12, 1.6), ""]
    })
    onPaint: {
        const c = getContext("2d"), [lines, solid] = signs[kind] ?? signs.app
        c.reset()
        c.scale(width / 24, height / 24)
        c.strokeStyle = c.fillStyle = color
        c.lineWidth = 2
        c.lineCap = c.lineJoin = "round"
        for (const [path, full] of [[lines, false], [solid, true]]) {
            if (!path) continue
            c.path = path
            if (full) c.fill()
            c.stroke()
        }
    }
}
