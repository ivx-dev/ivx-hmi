import QtQuick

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

    property var stations: []
    property string last: ""     // the last station seen here: the radio forgets it on stop
    property string pending: ""  // play, next, stop, or nothing
    property string refusal: ""
    property int calls: 0

    // The station that `play` starts: the title names it before it is pressed.
    readonly property var chosen: stations.find(s => s.id === last) ?? stations.find(s => !s.aside) ?? stations[0] ?? null

    readonly property string title: active ? (now.name ?? "") : (chosen?.name ?? qsTr("Internet radio"))
    readonly property string problem: refusal || said(now.problem, now.about)

    // Why it does not play, or would not do it.
    function said(problem, about) {
        const name = about || qsTr("The station")
        const other = " " + qsTr("Choose another station.")
        return problem ? ({
            didNotPlay: qsTr("%1: the station does not play.").arg(name) + other,
            stoppedAtOnce: qsTr("%1: the station stopped at once.").arg(name) + other,
            noSound: qsTr("%1: the station gave no sound in 8 seconds.").arg(name) + other,
            stoppedPlaying: qsTr("%1: the station stopped playing.").arg(name) + other,
            wentQuiet: qsTr("%1: the station went quiet.").arg(name) + other,
            noOtherStation: qsTr("There is no other station that plays."),
            playerNotReachable: qsTr("The player is not there."),
            playerNoAnswer: qsTr("The player does not answer."),
            playerRefused: qsTr("The player does not let the radio in."),
            otherSource: qsTr("Another source has the sound."),
            audioNoAnswer: qsTr("The car's sound does not answer."),
            audioGone: qsTr("The car's sound went away."),
            turnRanOut: qsTr("The radio's turn ran out."),
            noSuchStation: qsTr("There is no such station."),
            nothingPlays: qsTr("Nothing plays.")
        })[problem] ?? qsTr("The radio stopped.") : ""
    }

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
        if (id) call("play", {station: id})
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
            refusal = came ? said(answer.problem, "") || qsTr("The radio could not do it.") : qsTr("The radio did not answer.")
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
