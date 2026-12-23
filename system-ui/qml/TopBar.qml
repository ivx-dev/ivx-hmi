import QtQuick
import QtQuick.Layouts

// Top bar: Home, one button per registered feature with a full presentation,
// the selection status, the master volume, the clock and the mic
// that shows and hides Nina. The volume shows AUD's confirmed base gain and mute,
// never the ducked gain; the buttons send intents to AUD and decide nothing.
Rectangle {
    id: bar
    required property QtObject host
    required property QtObject features
    required property QtObject layout
    required property QtObject audio
    required property QtObject persona  // PersonaComponent, or null without one

    color: Theme.background

    component BarButton: Rectangle {
        id: button
        property string text
        property string icon
        property bool current
        signal clicked
        implicitWidth: content.implicitWidth + 28
        implicitHeight: 40
        radius: 20
        color: current ? Theme.accent : (area.pressed ? Theme.raised : "transparent")
        Row {
            id: content
            anchors.centerIn: parent
            spacing: 8
            Icon {
                visible: button.icon !== ""
                anchors.verticalCenter: parent.verticalCenter
                name: button.icon
                color: label.color
            }
            Text {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                text: button.text
                color: button.current ? "#101010" : Theme.text
                font.pixelSize: 16
                font.weight: button.current ? Font.DemiBold : Font.Normal
            }
        }
        MouseArea { id: area; anchors.fill: parent; onClicked: button.clicked() }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 6

        // Home and the plugins. More than fit are reached by moving the row sideways.
        Flickable {
            id: row
            objectName: "launchers"
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: buttons.width
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            function show(button: Item) {
                contentX = Math.max(0, Math.min(button.x, Math.max(contentX, button.x + button.width - width)))
            }
            Row {
                id: buttons
                height: parent.height
                spacing: 6
                BarButton {
                    objectName: "launcher.home"
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "home"
                    text: qsTr("Home")
                    current: bar.host.mode === "home"
                    onCurrentChanged: if (current) row.show(this)
                    onClicked: bar.host.home("launcher")
                }
                Repeater {
                    model: bar.features
                    BarButton {
                        required property string featureId
                        required property string name
                        required property bool launcher
                        required property string fullPresentation
                        required property var model  // its `state` and `icon` roles: an Item has a `state` of its own
                        objectName: "launcher." + featureId
                        anchors.verticalCenter: parent?.verticalCenter
                        visible: launcher && fullPresentation !== ""
                        icon: model.icon || "app"
                        // The reason is Core's, for the log; a press tries again.
                        text: model.state === "Failed" ? qsTr("%1: failed").arg(name) : name
                        // Highlight only what L8 confirms as applied; a pending selection is dimmed.
                        current: bar.host.active === fullPresentation
                        opacity: bar.host.pending === fullPresentation ? 0.5 : 1
                        onCurrentChanged: if (current) row.show(this)
                        onClicked: bar.host.select(fullPresentation, "launcher")
                    }
                }
            }
        }
        Text {
            objectName: "status"
            visible: text !== ""
            Layout.maximumWidth: 200
            Layout.leftMargin: 8
            text: bar.host.status
            elide: Text.ElideRight
            color: Theme.accent
            font.pixelSize: 13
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
        Text {
            objectName: "nina.away"
            visible: mic.mood === "away" && !mic.open  // on her picture she says it herself
            text: qsTr("Nina is away")
            color: Theme.muted
            font.pixelSize: 13
        }
        Rectangle {
            id: mic
            readonly property string mood: bar.persona?.mood ?? ""
            readonly property color tone: mood === "asleep" || mood === "away" ? Theme.muted : Theme.accent
            objectName: "mic"
            readonly property bool open: bar.layout.personaExpanded
            readonly property color ink: open ? "#101010" : tone
            Layout.leftMargin: 8
            implicitWidth: 40
            implicitHeight: 40
            radius: 20
            color: micArea.pressed ? Theme.raised : open ? tone : Theme.surface
            border.color: tone
            // A drawn microphone, filled while Nina is there: it shows and hides her and grants nothing.
            // Grey: she sleeps or is away. It pulses while she hears someone.
            SequentialAnimation on opacity {
                running: mic.mood === "hearing"
                loops: Animation.Infinite
                onStopped: mic.opacity = 1
                NumberAnimation { to: 0.4; duration: 500 }
                NumberAnimation { to: 1; duration: 500 }
            }
            Rectangle { x: 15; y: 9; width: 10; height: 15; radius: 5; color: mic.ink }
            Rectangle { x: 19; y: 26; width: 2; height: 5; color: mic.ink }
            Rectangle { x: 14; y: 31; width: 12; height: 2; color: mic.ink }
            MouseArea { id: micArea; anchors.fill: parent; onClicked: mic.open ? bar.host.minimize() : bar.host.restore() }
        }
    }
}
