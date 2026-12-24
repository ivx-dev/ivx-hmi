import QtQuick as Q

// The settings of any plugin, from its plugin.yaml (`settings`: key, label, unit, note) and what its
// process says of each (plugins/common/SettingsView.h). A change is sent at once, alone; what
// is shown is what the process answered.
Content {
    id: panel
    property string plugin
    property var settings: []
    property var now: ({})          // key -> {kind, value, default, min, max, step, options}
    property var setBack: []
    property string wrong           // the key whose last value was not taken
    property string trouble
    property bool sending: false
    readonly property bool here: model.available

    function take(came, answer) {
        if (!came) return false
        now = answer.settings
        setBack = answer.set_back
        return true
    }
    function read() {
        if (!here) return
        if (!model.call("settings", {}, (came, answer) => { if (!take(came, answer)) again.restart() })) again.restart()
    }
    function set(key, value) {
        sending = true
        wrong = trouble = ""
        const sent = model.call("settings_set", {[key]: value}, (came, answer) => {
            sending = false
            if (!take(came, answer)) trouble = qsTr("No answer: nobody knows whether it was set.")
            else if (!answer.done && answer.wrong) wrong = key
            else if (!answer.done) trouble = qsTr("It could not be kept.")
        })
        if (!sent) {
            sending = false
            trouble = qsTr("It is not there now.")
        }
    }
    onHereChanged: {
        sending = false
        read()
    }
    Q.Component.onCompleted: read()
    Q.Connections {     // changed elsewhere: a change of the settings is a change of the state
        target: panel.model
        property var seen
        function onChanged() {
            if (panel.model.revision === seen) return
            seen = panel.model.revision
            if (!panel.sending) panel.read()
        }
    }
    Q.Timer { id: again; interval: 2000; onTriggered: panel.read() }

    Warn { visible: text !== ""; text: panel.trouble }
    Q.Repeater {
        model: panel.settings
        Q.Column {
            id: one
            required property var modelData
            readonly property string key: modelData.key
            readonly property var is: panel.now[key] ?? null
            readonly property string name: panel.plugin + ".set." + key
            width: parent?.width ?? 0
            spacing: Look.px(2)
            Row {
                label: one.modelData.label
                enabled: panel.here && !panel.sending
                Q.Loader {
                    sourceComponent: !one.is ? null : ({toggle: toggle, number: number, choice: choice, text: typed, url: typed})[one.is.kind] ?? null
                    readonly property real room: parent.room
                }
            }
            Note {
                objectName: one.name + ".note"
                visible: text !== ""
                text: one.modelData.note ?? ""
            }
            Warn {
                visible: panel.wrong === one.key
                text: one.is?.kind === "number" ? qsTr("From %1 to %2.").arg(one.is.min).arg(one.is.max)
                    : one.is?.kind === "url" ? qsTr("An address begins with https:// or http://.") : qsTr("This cannot be taken.")
            }
            Note {
                objectName: one.name + ".parked"
                visible: !panel.model.typing && (one.is?.kind === "text" || one.is?.kind === "url")
                text: qsTr("It can be typed when the car is parked.")
            }
            Note {
                visible: panel.setBack.includes(one.key)
                text: qsTr("Set back to its default after an update.")
            }
            Q.Component { id: toggle; Switch { objectName: one.name; on: one.is.value; onToggled: on => panel.set(one.key, on) } }
            Q.Component {
                id: number
                Slider {
                    objectName: one.name
                    from: one.is.min
                    to: one.is.max
                    step: one.is.step || (Number.isInteger(one.is.min) && Number.isInteger(one.is.max) && Number.isInteger(one.is.default) ? 1 : 0)
                    value: one.is.value
                    unit: one.modelData.unit
                    onMoved: value => panel.set(one.key, value)
                }
            }
            Q.Component { id: choice; Choice { objectName: one.name; width: parent.room; options: one.is.options; value: one.is.value; onChosen: key => panel.set(one.key, key) } }
            Q.Component { id: typed; Field { objectName: one.name; allowed: panel.model.typing; kind: one.is.kind; value: one.is.value; onChanged: value => panel.set(one.key, value) } }
        }
    }
}
