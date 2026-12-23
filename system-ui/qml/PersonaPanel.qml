import QtQuick

// Nina's region, 370x400, hers from edge to edge (IVX-HMI 20.3): her own window (the
// persona component, contract ivx.persona/1) is placed over it; the region itself only
// shows what is true while her window is not there. Her orb among the tabs brings her back.
Rectangle {
    id: panel
    required property QtObject persona  // PersonaComponent, or null without one
    color: Theme.background

    // Nina's region: her window covers it exactly. Underneath, the truth about her.
    Item {
        objectName: "persona.region"
        anchors.fill: parent
        Column {
            anchors.centerIn: parent
            spacing: 8
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 72; height: 72; radius: 36
                color: "transparent"
                border.color: Theme.accent
                border.width: 2
                opacity: panel.persona && panel.persona.state === "ready" ? 1 : 0.4
            }
            Text {
                objectName: "persona.fallback"
                anchors.horizontalCenter: parent.horizontalCenter
                horizontalAlignment: Text.AlignHCenter
                text: !panel.persona ? qsTr("No persona component")
                    : panel.persona.state === "ready" ? ""
                    : panel.persona.state === "restarting" ? qsTr("Nina is restarting…")
                    : panel.persona.state === "invalid" ? qsTr("Nina is unavailable")
                    : qsTr("Nina is starting…")
                color: Theme.muted
                font.pixelSize: 13
            }
        }
    }
}
