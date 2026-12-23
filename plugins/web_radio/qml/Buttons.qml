import QtQml
import IVX.Catalog

// The radio's buttons, as in a car (Live's musicButtons, on Home): the station before, one for play and pause, another.
Controls {
    id: buttons
    required property QtObject radio
    readonly property bool free: radio.available && radio.pending === ""

    Button {
        objectName: "web-radio.previous"
        icon: "previous"
        ghost: true
        busy: buttons.radio.pending === "previous"
        enabled: buttons.free && buttons.radio.before !== ""
        onPressed: buttons.radio.previous()
    }
    Button {
        objectName: "web-radio.play"
        icon: buttons.radio.active ? "pause" : "play"
        busy: ["play", "stop"].includes(buttons.radio.pending)
        enabled: buttons.free && (buttons.radio.active || buttons.radio.chosen !== null)
        onPressed: buttons.radio.active ? buttons.radio.stop() : buttons.radio.play(buttons.radio.chosen.id)
    }
    Button {
        objectName: "web-radio.next"
        icon: "next"
        ghost: true
        busy: buttons.radio.pending === "next"
        enabled: buttons.free && buttons.radio.station !== ""
        onPressed: buttons.radio.next()
    }
}
