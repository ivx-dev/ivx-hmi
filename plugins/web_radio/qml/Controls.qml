import QtQuick

// Play or stop, one button, and the next station.
Row {
    id: controls
    required property QtObject radio
    readonly property bool free: radio.available && radio.pending === ""
    spacing: 12

    Control {
        objectName: "web-radio.play"
        kind: controls.radio.active ? "stop" : "play"
        strong: true
        busy: ["play", "stop"].includes(controls.radio.pending)
        enabled: controls.free && (controls.radio.active || controls.radio.chosen !== null)
        onPressed: controls.radio.active ? controls.radio.stop() : controls.radio.play(controls.radio.chosen.id)
    }
    Control {
        objectName: "web-radio.next"
        kind: "next"
        busy: controls.radio.pending === "next"
        enabled: controls.free && controls.radio.station !== ""
        onPressed: controls.radio.next()
    }
}
