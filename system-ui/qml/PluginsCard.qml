import QtQuick as Q
import IVX.Catalog

// Live's Plugins card (nina-cards.js, NinaPluginsCard), as far as the car has it: each plugin, what is with
// it, and Configure when it has a card of settings on this page. Installing is not here yet.
Frame {
    id: frame
    required property Q.QtObject features
    required property Q.QtObject host
    plugin: "plugins"
    title: qsTr("Plugins")
    icon: "app"
    kind: "settings"
    scene: ["qrc:/qt/qml/IVX/Catalog/scenes/explain/1.webp", "qrc:/qt/qml/IVX/Catalog/scenes/explain/2.webp"]
    model: Q.QtObject {
        readonly property bool available: true
        readonly property string link: "up"
    }
    content: Content {
        model: frame.model
        line: qsTr("what she can do, and where it comes from")
        Q.Repeater {
            model: frame.features
            Q.Column {
                id: one
                required property string featureId
                required property string name
                required property string version
                required property bool available
                required property string error
                required property string ninaRefuses  // in her words
                required property var model  // its `state` role: an Item has a `state` of its own
                readonly property string now: one.model.state
                readonly property var process: one.model.process  // the supervisor's word, before what the plugin says
                width: parent?.width ?? 0
                Q.Row {
                    readonly property real room: width
                    width: parent.width
                    height: 43  // Live's button at the car's scale, with or without one
                    spacing: 10
                    Heading { text: one.name; width: Math.min(implicitWidth, 260); anchors.verticalCenter: parent.verticalCenter }
                    Note {
                        width: implicitWidth
                        objectName: "plugins." + one.featureId + ".version"
                        anchors.verticalCenter: parent.verticalCenter
                        visible: text !== ""
                        text: one.version
                    }
                    Pill {
                        anchors.verticalCenter: parent.verticalCenter
                        objectName: "plugins." + one.featureId
                        text: one.process.stopped ? qsTr("stopped") : one.now === "Failed" ? qsTr("failed") : one.now === "Disabled" ? qsTr("off")
                            : one.now === "Ready" || one.now === "Active" ? !one.available ? qsTr("not answering") : one.ninaRefuses ? qsTr("Nina does not take it") : qsTr("ready")
                            : qsTr("starting")
                        tone: one.process.stopped || one.now === "Failed" || text === qsTr("Nina does not take it") ? "warn" : text === qsTr("ready") ? "good" : "plain"
                    }
                    Button {
                        objectName: "plugins." + one.featureId + ".start"
                        anchors.verticalCenter: parent.verticalCenter
                        visible: one.process.stopped
                        ghost: true
                        text: qsTr("Start again")
                        onPressed: frame.features.restart(one.featureId)
                    }
                    Button {
                        objectName: "plugins." + one.featureId + ".configure"
                        anchors.verticalCenter: parent.verticalCenter
                        visible: frame.host.configurable.includes(one.featureId)
                        ghost: true
                        text: qsTr("Configure")
                        onPressed: frame.host.settings(one.featureId, "settings")
                    }
                }
                Warn {
                    objectName: "plugins." + one.featureId + ".process"
                    visible: text !== ""
                    text: !one.process.stopped ? one.process.overMemory ? qsTr("It used more memory than it may, and was started again.") : ""
                        : one.process.failures === 0 ? ""
                        : (one.process.failures === 1 ? qsTr("It failed once") : qsTr("It failed %1 times").arg(one.process.failures))
                            + (one.process.overMemory ? qsTr(", the last time because it used more memory than it may.") : ".")
                }
                Warn {  // it works by touch all the same
                    objectName: "plugins." + one.featureId + ".nina"
                    visible: text !== ""
                    text: one.available && !one.process.stopped ? one.ninaRefuses : ""
                }
                Warn { visible: text !== ""; text: one.error }
            }
        }
    }
}
