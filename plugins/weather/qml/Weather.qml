import QtQml

// What the card and the panel share: the weather's state in words.
QtObject {
    id: weather
    required property QtObject model

    readonly property var now: model.state
    readonly property string phase: now.phase ?? ""     // off, noPlace, loading, ready, unreachable
    readonly property bool ready: phase === "ready"
    readonly property bool invented: now.invented === true

    readonly property string title: !ready ? ""
        : now.celsius === undefined ? qsTr("No forecast for now")
        : degrees(now.celsius) + (now.words ? ", " + now.words : "")
    readonly property string line: ({
        off: qsTr("Off"),
        noPlace: qsTr("The car does not know where it is"),
        loading: qsTr("Asking for the forecast…"),
        ready: now.low === undefined ? "" : qsTr("Today %1 to %2").arg(Math.round(now.low)).arg(degrees(now.high)),
        unreachable: qsTr("The weather service does not answer")
    })[phase] ?? ""
    readonly property string tone: phase === "unreachable" || phase === "noPlace" ? "warn" : ""
    readonly property string caution: ready && invented ? qsTr("Stand-in: not a real forecast")
        : now.standIn === true ? qsTr("Stand-in: not the car's place") : ""

    function degrees(value) { return Math.round(value) + " °C" }
    function sky(step) {  // what is not known is not said
        const rain = step.rain > 0 ? qsTr("%1 mm").arg(Number(step.rain).toFixed(1)) : ""
        return [step.words, rain].filter(s => s).join(", ")
    }
}
