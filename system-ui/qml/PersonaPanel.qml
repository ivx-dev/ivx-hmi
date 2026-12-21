import QtQuick

// Nina's region (prototype §4.1), 370x400. Nina's native Qt view (nina-kiosk
// qt/) is adapted to fill it later; this is a labelled placeholder with the
// real header and the minimize control.
Rectangle {
    id: panel
    required property QtObject host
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

    Rectangle {
        objectName: "persona.surface"
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 12
        anchors.topMargin: 0
        radius: Theme.radius
        color: Theme.raised
        Column {
            anchors.centerIn: parent
            spacing: 8
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 72; height: 72; radius: 36
                color: "transparent"
                border.color: Theme.accent
                border.width: 2
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Persona surface\nplaceholder (Nina Qt view later)")
                color: Theme.muted
                font.pixelSize: 13
            }
        }
    }
}
