import QtQml

// What the card and the panel share: the radio's state in words, and its three calls.
// Nothing here says what the radio does; its state does. A call is `pending` until its
// answer, and the state it led to comes before that; a refusal is shown from the answer.
QtObject {
    id: radio
    required property QtObject model

    readonly property var now: model.state
    readonly property bool available: model.available
    readonly property string what: now.state ?? ""  // stopped, waiting, starting, playing, paused
    readonly property bool active: ["waiting", "starting", "playing", "paused"].includes(what)
    readonly property string station: now.station ?? ""
    readonly property string before: now.before ?? ""   // the station heard before this one

    property var stations: []
    property string last: ""     // the last station seen here: the radio forgets it on stop
    property string pending: ""  // previous, play, next, stop, or nothing
    property string refusal: ""
    property int calls: 0

    // The station that `play` starts.
    readonly property var chosen: stations.find(s => s.id === last) ?? stations.find(s => !s.aside) ?? stations[0] ?? null

    // A refusal is said while it goes on playing; what stopped it, only while it is stopped.
    readonly property string problem: refusal || (active ? "" : said(now.problem, now.about))

    // Why it does not play, or would not do it: Live's one short line (nina-domain-card.js, radioWarning).
    function said(problem, about) {
        const whole = about || qsTr("The station")
        const name = whole.length > 26 ? whole.slice(0, 25).trimEnd() + "…" : whole
        const other = " · " + qsTr("choose another")
        return problem ? ({
            didNotPlay: qsTr("%1 does not play").arg(name) + other,
            stoppedAtOnce: qsTr("%1 stopped at once").arg(name) + other,
            noSound: qsTr("No sound from %1").arg(name) + other,
            stoppedPlaying: qsTr("%1 stopped").arg(name) + other,
            wentQuiet: qsTr("%1 went silent").arg(name) + other,
            noOtherStation: qsTr("There is no other station that plays"),
            playerNotReachable: qsTr("The player is not there"),
            playerNoAnswer: qsTr("The player is not answering"),
            playerRefused: qsTr("The player does not let the radio in"),
            otherSource: qsTr("Another source has the sound"),
            audioNoAnswer: qsTr("The car's sound does not answer"),
            audioGone: qsTr("The car's sound went away"),
            turnRanOut: qsTr("The radio's turn ran out"),
            noSuchStation: qsTr("There is no such station"),
            nothingPlays: qsTr("Nothing plays"),
            noInternet: qsTr("No internet · the radio plays again when it is back")  // no "choose another": none plays
        })[problem] ?? qsTr("The radio stopped") : ""
    }

    // Under the title, as Live's: what plays, or what to do.
    readonly property string line: ({
        waiting: ({  // no cause but the one the audio service told
            otherSound: qsTr("Waiting for another sound · %1"),
            carsSound: qsTr("Waiting for the car's sound · %1")
        })[now.waits] ?? "… %1",
        starting: "… %1",
        playing: "%1",
        paused: qsTr("Paused by the car · %1"),
        stopped: qsTr("ask for a station")
    }[what] ?? "").replace("%1", () => now.name ?? "")

    function play(id) {
        if (id) call("play", {station: id})
    }
    function previous() {
        call("play", {station: before})
        if (pending) pending = "previous"
    }
    function next() { call("next") }
    function stop() { call("stop") }

    // The controls are off while one is pending or nobody is there.
    function call(name, what) {
        const mine = ++calls
        pending = name
        refusal = ""
        const sent = model.call(name, what ?? {}, (came, answer) => {
            if (mine !== calls) return
            pending = ""
            if (came && answer.done) return
            forget.restart()
            refusal = came ? said(answer.problem, "") || qsTr("The radio could not do it") : qsTr("The radio did not answer")
        })
        if (!sent) pending = ""
    }
    onNowChanged: {
        if (station) last = station
        refusal = ""  // the state speaks for itself again
    }
    onAvailableChanged: if (!available) {
        ++calls  // an answer still to come is not this start's
        pending = ""
    }

    // The list, and which of it gave no sound: after a problem, "aside" may have changed.
    readonly property string listed: available ? (now.problem ?? "") + " " + station + " " : ""
    onListedChanged: read()
    Component.onCompleted: read()
    function read() {
        if (!available) return
        const wanted = listed
        const sent = model.call("list", {}, (came, answer) => {
            if (wanted !== listed) return
            if (came) stations = answer.stations ?? []
            else again.restart()
        })
        if (!sent) again.restart()
    }
    // Said for a while; what the radio does is still true under it.
    property Timer forget: Timer { interval: 4000; onTriggered: radio.refusal = "" }
    property Timer again: Timer { interval: 2000; onTriggered: radio.read() }
}
