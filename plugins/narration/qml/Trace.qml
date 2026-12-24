import QtQml

// What the card and the panel share: the steps that were seen here, the newest first, and each in words.
// The state is her newest twelve; the pages before it are asked for, and stay while the panel is open.
QtObject {
    id: trace
    required property QtObject model

    readonly property var now: model.state
    property var steps: []
    property real earlier: 0      // the number to ask by for those before the last one here; 0: there is none
    property bool pending: false
    property string refusal

    readonly property string newest: steps.length ? [steps[0].what, ended(steps[0])].filter(Boolean).join(" · ") : ""

    onNowChanged: take()
    Component.onCompleted: take()

    // A new page goes before what is here, if it reaches it. Else steps between the two were not seen, or her log is
    // another one: it begins with this page again.
    function take() {
        const page = now.steps
        if (!page) return
        const had = steps.length ? steps[0].number : 0
        const oldest = page.length ? page[page.length - 1].number : 0
        if (had && page.length && page[0].number >= had && oldest <= had) {
            steps = page.concat(steps.filter(s => s.number < oldest))
        } else {
            steps = page
            earlier = now.earlier ?? 0
        }
    }
    function more() {
        const by = earlier
        refusal = ""
        pending = model.call("earlier", {number: by}, (came, answer) => {
            pending = false
            if (by !== earlier) return      // it began again meanwhile
            if (!came || !answer.done) {
                refusal = qsTr("Nina did not answer")
                return
            }
            const last = steps.length ? steps[steps.length - 1].number : 0
            steps = steps.concat(answer.steps.filter(s => s.number < last))
            earlier = answer.earlier
        })
    }

    function ended(step) {
        return ({
            noted: qsTr("noted"),
            done: qsTr("done"),
            sent: qsTr("sent"),
            asks: qsTr("asks first"),
            left: qsTr("not done"),
            failed: qsTr("failed")
        })[step.end] ?? (step.reason || qsTr("not known"))
    }
    function asked(step) { return step.who ? qsTr("for the %1").arg(step.who) : "" }
    // A rule's sentence; of one that has none, its name.
    function because(why) { return why.says || why.rule }
    function items() {
        return steps.map(s => ({
            key: String(s.number), name: s.what, time: Qt.formatTime(new Date(s.at * 1000), "HH:mm"),
            words: s.why.length ? because(s.why[0]) : asked(s), mark: ended(s), warn: s.end === "failed"
        }))
    }
}
