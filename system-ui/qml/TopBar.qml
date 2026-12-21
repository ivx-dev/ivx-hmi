import QtQuick
import QtQuick.Layouts

// Top bar: Home, one button per registered feature with a full presentation,
// the selection status, the clock and (Nina minimized) the mic that restores her.
Rectangle {
    id: bar
    required property QtObject host
    required property QtObject features
    required property QtObject layout

    color: Theme.background

    component BarButton: Rectangle {
        id: button
        property string text
        property bool current
        signal clicked
        implicitWidth: label.implicitWidth + 28
        implicitHeight: 40
        radius: 20
        color: current ? Theme.accent : (area.pressed ? Theme.raised : "transparent")
        Text {
            id: label
            anchors.centerIn: parent
            text: button.text
            color: button.current ? "#101010" : Theme.text
            font.pixelSize: 16
            font.weight: button.current ? Font.DemiBold : Font.Normal
        }
        MouseArea { id: area; anchors.fill: parent; onClicked: button.clicked() }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 6

        BarButton {
            objectName: "launcher.home"
            text: qsTr("Home")
            current: bar.host.mode === "home"
            onClicked: bar.host.home("launcher")
        }
        Repeater {
            model: bar.features
            BarButton {
                required property string featureId
                required property string name
                required property bool launcher
                required property string fullPresentation
                objectName: "launcher." + featureId
                visible: launcher && fullPresentation !== ""
                text: name
                // Highlight only what L8 confirms as applied; a pending selection is dimmed.
                current: bar.host.active === fullPresentation
                opacity: bar.host.pending === fullPresentation ? 0.5 : 1
                onClicked: bar.host.select(fullPresentation, "launcher")
            }
        }
        Text {
            objectName: "status"
            Layout.fillWidth: true
            Layout.leftMargin: 8
            text: bar.host.status
            elide: Text.ElideRight
            color: Theme.accent
            font.pixelSize: 13
        }
        Text {
            objectName: "policy"
            text: "L8 reference"
            color: Theme.muted
            font.pixelSize: 11
            Rectangle {
                anchors.fill: parent
                anchors.margins: -4
                color: "transparent"
                border.color: Theme.line
                radius: 4
            }
        }
        Text {
            id: clock
            Layout.leftMargin: 10
            color: Theme.text
            font.pixelSize: 20
            font.weight: Font.DemiBold
            text: Qt.formatTime(new Date(), "hh:mm")
            Timer {
                interval: 10000; running: true; repeat: true
                onTriggered: clock.text = Qt.formatTime(new Date(), "hh:mm")
            }
        }
        Rectangle {
            id: mic
            objectName: "mic"
            visible: !bar.layout.personaExpanded
            Layout.leftMargin: 8
            implicitWidth: 40
            implicitHeight: 40
            radius: 20
            color: micArea.pressed ? Theme.raised : Theme.surface
            border.color: Theme.accent
            // A drawn microphone: it restores Nina's panel and grants nothing.
            Rectangle { x: 15; y: 9; width: 10; height: 15; radius: 5; color: Theme.accent }
            Rectangle { x: 19; y: 26; width: 2; height: 5; color: Theme.accent }
            Rectangle { x: 14; y: 31; width: 12; height: 2; color: Theme.accent }
            MouseArea { id: micArea; anchors.fill: parent; onClicked: bar.host.restore() }
        }
    }
}
