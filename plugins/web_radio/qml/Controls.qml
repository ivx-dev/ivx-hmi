import QtQml
import IVX.Catalog

// Play or stop, one button, and the next station.
Row {
    id: controls
    required property QtObject radio
    readonly property bool free: radio.available && radio.pending === ""

    Button {
        objectName: "web-radio.play"
        icon: controls.radio.active ? "stop" : "play"
        busy: ["play", "stop"].includes(controls.radio.pending)
        enabled: controls.free && (controls.radio.active || controls.radio.chosen !== null)
        onPressed: controls.radio.active ? controls.radio.stop() : controls.radio.play(controls.radio.chosen.id)
    }
    Button {
        objectName: "web-radio.next"
        icon: "next"
        ghost: true
        busy: controls.radio.pending === "next"
        enabled: controls.free && controls.radio.station !== ""
        onPressed: controls.radio.next()
    }
}
