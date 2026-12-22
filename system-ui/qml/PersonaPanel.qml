import QtQuick

// Nina's region (prototype §2, mockup A), 370x400: the System UI's header (her name and
// the minimize control) over persona.region, 370x336. Nina's own window (the
// persona component, contract ivx.persona/1) is placed over that region; the
// region itself only shows what is true while her window is not there.
Rectangle {
    id: panel
    required property QtObject host
    required property QtObject persona  // PersonaComponent, or null without one
    color: Theme.surface

    Rectangle { width: 1; height: parent.height; color: Theme.line }

    Item {
        id: header
        width: parent.width
        height: 64
        Text {
            anchors.left: parent.left
            anchors.leftMargin: 18
            anchors.verticalCenter: parent.verticalCenter
            text: "Nina"
            color: Theme.text
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }
        Rectangle {
            objectName: "persona.minimize"
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            width: 40
            height: 40
            radius: 20
            color: minimizeArea.pressed ? Theme.raised : "transparent"
            border.color: Theme.line
            Rectangle { anchors.centerIn: parent; width: 14; height: 2; color: Theme.text }
            MouseArea { id: minimizeArea; anchors.fill: parent; onClicked: panel.host.minimize() }
        }
    }

    // Nina's region: her window covers it exactly. Underneath, the truth about her.
    Item {
        objectName: "persona.region"
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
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
