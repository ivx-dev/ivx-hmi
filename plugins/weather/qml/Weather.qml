import QtQml

// What the card and the panel share: the weather's state in words.
QtObject {
    id: weather
    required property QtObject model

    readonly property var now: model.state
    readonly property string phase: now.phase ?? ""     // off, noPlace, loading, ready, unreachable
    readonly property bool ready: phase === "ready"
    readonly property bool unset: now.link === "unset"          // nobody can be asked, whatever the person says
    readonly property bool invented: now.invented === true

    readonly property string title: !ready ? ""
        : now.celsius === undefined ? qsTr("No forecast for now")
        : degrees(now.celsius) + (now.words ? ", " + now.words : "")
    readonly property string line: unset ? qsTr("The weather service is not set up in this car") : ({
        off: qsTr("Off"),
        noPlace: qsTr("The car does not know where it is"),
        loading: qsTr("Asking for the forecast…"),
        ready: now.low === undefined ? "" : qsTr("Today %1 to %2").arg(Math.round(now.low)).arg(degrees(now.high)),
        unreachable: now.link === "refused" ? qsTr("The weather service refuses to answer") : qsTr("The weather service does not answer")
    })[phase] ?? ""
    readonly property string caution: ready && invented ? qsTr("Stand-in: not a real forecast")
        : now.standIn === true ? qsTr("Stand-in: not the car's place") : ""

    function degrees(value) { return Math.round(value) + " °C" }
    function sky(step) {  // what is not known is not said
        return [step.words, wet(step)].filter(s => s).join(", ")
    }

    // Nina Live's one line: now, today and the next two days (nina-live services/weather, side.html's weather card).
    readonly property string sentence: {
        if (!ready) return phase === "off" && !unset ? qsTr("Off. Open it to allow the car's area to be sent.") : line
        const days = (ahead.days ?? []).slice(0, 3).map((d, i) =>
            [dayName(d, i), d.words, qsTr("%1/%2 °C").arg(Math.round(d.low)).arg(Math.round(d.high)), wet(d)].filter(s => s).join(" "))
        return (invented ? qsTr("Stand-in: ") : "") + [title, days.join(", ")].filter(s => s).join("; ")
    }
    function dayName(day, at) {
        return at ? new Date(day.year, day.month - 1, day.day).toLocaleDateString(Qt.locale(), "ddd") : qsTr("today")
    }
    function wet(step) { return step.rain > 0 ? qsTr("%1 mm").arg(Number(step.rain).toFixed(1)) : "" }

    property var ahead: ({})
    // The forecast is asked for, and again at each change of the state.
    readonly property string wanted: model.available && ready ? String(model.revision) : ""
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
    property Timer again: Timer { interval: 2000; onTriggered: weather.read() }
}
