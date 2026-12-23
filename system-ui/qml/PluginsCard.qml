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
                required property bool available
                required property string error
                required property var model  // its `state` role: an Item has a `state` of its own
                readonly property string now: one.model.state
                width: parent?.width ?? 0
                Q.Row {
                    readonly property real room: width
                    width: parent.width
                    height: 43  // Live's button at the car's scale, with or without one
                    spacing: 10
                    Heading { text: one.name; width: Math.min(implicitWidth, 260); anchors.verticalCenter: parent.verticalCenter }
                    Pill {
                        anchors.verticalCenter: parent.verticalCenter
                        objectName: "plugins." + one.featureId
                        text: one.now === "Failed" ? qsTr("failed") : one.now === "Disabled" ? qsTr("off")
                            : one.now === "Ready" || one.now === "Active" ? one.available ? qsTr("ready") : qsTr("not answering")
                            : qsTr("starting")
                        tone: one.now === "Failed" ? "warn" : text === qsTr("ready") ? "good" : "plain"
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
                Warn { visible: text !== ""; text: one.error }
            }
        }
    }
}
