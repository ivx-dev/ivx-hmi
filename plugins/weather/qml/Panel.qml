import QtQml
import IVX.Catalog

// The full presentation: now, the next hours, the days; and the one question, whether the car's area may be sent.
Content {
    id: panel
    readonly property Weather weather: Weather { model: panel.model }
    property var ahead: ({})
    line: weather.line
    tone: weather.tone

    Heading {
        objectName: "weather.title"
        visible: text !== ""
        text: panel.weather.title
    }
    Warn {
        objectName: "weather.place"
        visible: text !== ""
        text: panel.weather.caution
    }
    Text {
        objectName: "weather.question"
        visible: panel.weather.phase === "off"
        text: qsTr("For the forecast, the car's area (about 11 km wide, not the exact place) goes to the Norwegian Meteorological Institute. May it? The answer is kept, for everyone in this car.")
    }
    Warn {
        objectName: "weather.trouble"
        visible: text !== ""
        text: panel.trouble
    }
    Button {
        objectName: "weather.play"
        visible: panel.weather.phase === "off"
        text: qsTr("Yes, send the area")
        enabled: panel.model.available
        busy: panel.sending
        onPressed: panel.allow(true)
    }
    List {
        objectName: "weather.hours"
        visible: panel.weather.ready
        tiles: true
        choosable: false
        items: (panel.ahead.steps ?? []).map((s, i) => ({key: String(i), time: s.time, name: panel.weather.degrees(s.celsius), words: panel.weather.sky(s)}))
    }
    List {
        objectName: "weather.days"
        visible: panel.weather.ready
        tiles: true
        choosable: false
        items: (panel.ahead.days ?? []).map((d, i) => ({
            key: String(i), time: i ? new Date(d.year, d.month - 1, d.day).toLocaleDateString(Qt.locale(), "ddd") : qsTr("Today"),
            name: qsTr("%1 to %2").arg(Math.round(d.low)).arg(panel.weather.degrees(d.high)), words: panel.weather.sky(d)
        }))
    }
    Note {
        objectName: "weather.source"
        visible: panel.weather.ready && !panel.weather.invented
        text: qsTr("Data: MET Norway, CC BY 4.0")
    }

    Button {
        objectName: "weather.forget"
        visible: panel.weather.phase !== "" && panel.weather.phase !== "off"
        ghost: true
        text: qsTr("No longer send the area")
        enabled: panel.model.available
        busy: panel.sending
        onPressed: panel.allow(false)
    }

    property bool sending: false
    property string trouble
    function allow(yes) {
        trouble = ""
        sending = model.call("settings_set", {send_area: yes}, (came, answer) => {
            sending = false
            if (!came || !answer.done) trouble = came ? qsTr("It could not be kept.") : qsTr("No answer: nobody knows whether it was set.")
        })
    }

    // The forecast is asked for, and again at each change of the state.
    readonly property string wanted: model.available && weather.ready ? String(model.revision) : ""
    onWantedChanged: read()
    Component.onCompleted: read()
    function read() {
        if (!wanted) return
        const mine = wanted
        const sent = model.call("ahead", {}, (came, answer) => {
            if (mine !== wanted) return
            if (came) ahead = answer
            else again.restart()
        })
        if (!sent) again.restart()
    }
    property Timer again: Timer { interval: 2000; onTriggered: panel.read() }
}
