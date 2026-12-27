import QtQuick

// What stands for Nina while she is small: her orb of Nina Live (nina-card.js, .orb), with the same
// looks: grey asleep, a ring while she hears someone, a ring that breathes while she speaks.
Item {
    id: orb
    property string mood
    readonly property bool dark: mood === "asleep" || mood === "away"
    signal clicked
    implicitWidth: Theme.px(42)
    implicitHeight: Theme.px(42)

    Rectangle {
        id: ring
        property real out: orb.mood === "hearing" ? Theme.px(6) : 0
        anchors.centerIn: parent
        width: parent.width + 2 * out
        height: width
        radius: width / 2
        color: orb.mood === "speaking" ? Theme.orbSpeaking : Theme.orbRing
        SequentialAnimation on out {
            running: orb.mood === "speaking"
            loops: Animation.Infinite
            onStopped: ring.out = Qt.binding(() => orb.mood === "hearing" ? Theme.px(6) : 0)
            NumberAnimation { from: 0; to: Theme.px(10); duration: 600; easing.type: Easing.InOutQuad }
            NumberAnimation { to: 0; duration: 600; easing.type: Easing.InOutQuad }
        }
    }
    Canvas {
        anchors.fill: parent
        readonly property bool dark: orb.dark
        onDarkChanged: requestPaint()
        onPaint: {
            const c = getContext("2d"), r = width / 2
            c.reset()
            // circle at 35% 35%, to the farthest corner; asleep: grayscale(.8) brightness(.55) of the two colours
            const g = c.createRadialGradient(0.7 * r, 0.7 * r, 0, 0.7 * r, 0.7 * r, 1.3 * r * Math.SQRT2)
            g.addColorStop(0, String(dark ? Theme.orbAsleepGlow : Theme.orbGlow))
            g.addColorStop(1, String(dark ? Theme.orbAsleepDeep : Theme.orbDeep))
            c.fillStyle = g
            c.beginPath()
            c.arc(r, r, r, 0, 2 * Math.PI)
            c.fill()
        }
    }
    MouseArea { anchors.fill: parent; onClicked: orb.clicked() }
}
