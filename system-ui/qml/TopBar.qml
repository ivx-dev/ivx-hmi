import QtQuick
import QtQuick.Layouts

// Top bar: Home, one button per registered feature with a full presentation,
// the selection status, the master volume, the clock and (Nina minimized) the
// mic that restores her. The volume shows AUD's confirmed base gain and mute,
// never the ducked gain; the buttons send intents to AUD and decide nothing.
Rectangle {
    id: bar
    required property QtObject host
    required property QtObject features
    required property QtObject layout
    required property QtObject audio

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
                required property var model  // its `state` role: an Item has a `state` of its own
                objectName: "launcher." + featureId
                visible: launcher && fullPresentation !== ""
                // The reason is Core's, for the log; a press tries again.
                text: model.state === "Failed" ? qsTr("%1: failed").arg(name) : name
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
        BarButton {
            objectName: "volume.down"
            text: "\u2212"
            onClicked: bar.audio.stepVolume(-1)
        }
        Text {
            objectName: "volume"
            Layout.minimumWidth: 44
            horizontalAlignment: Text.AlignHCenter
            text: bar.audio.muted ? qsTr("muted") : Math.round(bar.audio.baseGain * 100) + "%"
            color: bar.audio.degraded ? Theme.accent : Theme.text
            font.pixelSize: 15
        }
        BarButton {
            objectName: "volume.up"
            text: "+"
            onClicked: bar.audio.stepVolume(1)
        }
        Text {
            objectName: "audio.backend"
            visible: bar.audio.backend !== "pipewire"
            text: bar.audio.backend === "simulated" ? qsTr("sim") : qsTr("no audio")
            color: Theme.muted
            font.pixelSize: 11
        }
        BarButton {
            objectName: "volume.mute"
            text: bar.audio.muted ? qsTr("unmute") : qsTr("mute")
            current: bar.audio.muted
            onClicked: bar.audio.setMute(!bar.audio.muted)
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
