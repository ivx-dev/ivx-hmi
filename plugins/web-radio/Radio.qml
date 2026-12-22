import QtQuick

// What the card and the panel share: the module's state in words, and its three
// calls. Nothing here says what the radio does; the module's events do. A call is
// `pending` until the state it led to has arrived, and a refusal, which brings no
// event, is shown from the answer.
QtObject {
    id: radio
    required property QtObject model

    readonly property var now: model.state
    readonly property bool available: model.available
    readonly property string what: now.state ?? ""  // stopped, waiting, starting, playing, paused
    readonly property bool active: ["waiting", "starting", "playing", "paused"].includes(what)
    readonly property string station: now.station ?? ""

    property var stations: []
    property string last: ""     // the last station seen here: the module forgets it on stop
    property string pending: ""  // play, next, stop, or nothing
    property string refusal: ""
    property int calls: 0
    property var awaited: null   // {start, revision}: the state a call led to

    // The station that `play` starts: the title names it before it is pressed.
    readonly property var chosen: stations.find(s => s.id === last) ?? stations.find(s => !s.aside) ?? stations[0] ?? null

    readonly property string title: active ? (now.name ?? "") : (chosen?.name ?? qsTr("Internet radio"))
    readonly property string problem: refusal || (now.warning ?? "")

    // One word for the symbol, one line for the person.
    readonly property string mood: !available ? (model.link === "connecting" ? "waiting" : "away")
                                   : refusal ? "failed" : active ? what : problem ? "failed" : what === "stopped" ? "stopped" : ""
    readonly property string line: ({
        away: qsTr("The radio is not answering. This may be old."),
        waiting: available ? qsTr("Waiting for another sound to end…") : qsTr("Connecting…"),
        starting: qsTr("Starting…"),
        playing: qsTr("Playing"),
        paused: qsTr("Paused by the car. It goes on by itself."),
        failed: problem,
        stopped: qsTr("Stopped")
    })[mood] ?? ""

    function play(id) {
        if (id) call("play", "/ui/play", {station: id})
    }
    function next() { call("next", "/ui/next", {}) }
    function stop() { call("stop", "/ui/stop", {}) }

    // The controls are off while one is pending or nobody is there.
    function call(name, route, body) {
        const mine = ++calls
        pending = name
        refusal = ""
        awaited = null
        const sent = model.post(route, body, (status, answer) => {
            if (mine !== calls) return
            if (status === 200) {
                awaited = {start: answer.start, revision: answer.revision}
                arrived()
            } else {
                pending = ""
                forget.restart()
                refusal = status ? (answer.error ?? qsTr("The radio could not do it.")) : qsTr("The radio did not answer.")
            }
        })
        if (!sent) pending = ""
    }
    function arrived() {
        if (awaited && (now.start !== awaited.start || now.revision >= awaited.revision)) {
            pending = ""
            awaited = null
        }
    }
    onNowChanged: {
        if (station) last = station
        refusal = ""  // the state speaks for itself again
        arrived()
    }
    onAvailableChanged: if (!available) {
        ++calls  // an answer still to come is not this start's
        pending = ""
        awaited = null
    }

    // The list, and which of it gave no sound: after a warning, "aside" may have changed.
    readonly property string listed: available ? now.start + " " + (now.warning ?? "") + " " + station : ""
    onListedChanged: read()
    Component.onCompleted: read()
    function read() {
        if (!available) return
        const wanted = listed
        const sent = model.get("/ui/stations", (status, answer) => {
            if (wanted !== listed) return
            if (status === 200) stations = answer.stations ?? []
            else again.restart()
        })
        if (!sent) again.restart()
    }
    // Said for a while; what the radio does is still true under it.
    property Timer forget: Timer { interval: 4000; onTriggered: radio.refusal = "" }
    property Timer again: Timer { interval: 2000; onTriggered: radio.read() }
}
