import QtQuick
import QtQuick.Layouts

// The tabs of Nina Live (side.html, nav): Home, which stays where it is, then one per plugin and Settings as the last, in a
// row that scrolls sideways and fades at an edge where more are that way. At the right end the time and, while Nina is small, her orb.
Rectangle {
    id: bar
    required property QtObject host
    required property QtObject features
    required property QtObject layout
    required property QtObject persona  // PersonaComponent, or null without one

    color: Theme.background

    component Tab: Rectangle {
        id: tab
        property string text
        property string icon
        property bool current
        property bool open      // it has the left pane, seen or folded away
        signal clicked
        implicitWidth: content.implicitWidth + 2 * Theme.px(12)
        implicitHeight: 2 * Math.round(Theme.px(17))    // whole pixels: Home and the row are placed by two layouts
        radius: height / 2
        color: current ? Theme.accent : Theme.pill
        border { width: open ? Theme.px(1.5) : 0; color: Theme.accent }
        Row {
            id: content
            anchors.centerIn: parent
            spacing: Theme.px(6)
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.px(18)
                height: Theme.px(18)
                name: tab.icon
                color: label.color
            }
            Text {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                text: tab.text
                textFormat: Text.PlainText
                color: tab.current ? "#ffffff" : Theme.muted
                font.pixelSize: Theme.px(14)
            }
        }
        MouseArea { anchors.fill: parent; onClicked: tab.clicked() }
    }
    component Fade: Rectangle {
        property bool toLeft
        width: Theme.px(40)
        height: parent.height
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: toLeft ? 0 : 1; color: Theme.background }
            GradientStop { position: toLeft ? 1 : 0; color: "#0014100e" }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.gap
        anchors.rightMargin: Theme.gap
        spacing: Theme.px(12)

        Tab {
            objectName: "launcher.home"
            Layout.rightMargin: Theme.px(4) - parent.spacing    // to the next as the others among themselves
            icon: "home"
            text: qsTr("Home")
            current: bar.host.mode === "home"
            onCurrentChanged: if (current) row.contentX = 0
            onClicked: bar.host.home("launcher")
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Flickable {
                id: row
                objectName: "launchers"
                anchors.fill: parent
                contentWidth: tabs.width
                contentHeight: height
                flickableDirection: Flickable.HorizontalFlick
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                function show(tab: Item) {
                    contentX = Math.max(0, Math.min(tab.x, Math.max(contentX, tab.x + tab.width - width)))
                }
                Row {
                    id: tabs
                    height: parent.height
                    spacing: Theme.px(4)
                    Repeater {
                        model: bar.features
                        Tab {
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
                            open: bar.host.pane === featureId
                            opacity: bar.host.pending === fullPresentation ? 0.5 : 1
                            onCurrentChanged: if (current) row.show(this)
                            onClicked: bar.host.select(fullPresentation, "launcher")
                        }
                    }
                    Tab {
                        objectName: "launcher.settings"
                        anchors.verticalCenter: parent.verticalCenter
                        icon: "settings"
                        text: qsTr("Settings")
                        current: bar.host.mode === "settings"
                        onCurrentChanged: if (current) row.show(this)
                        onClicked: bar.host.settings("", "launcher")
                    }
                }
            }
            Fade { objectName: "launchers.left"; toLeft: true; visible: row.contentX > 1 }
            Fade {
                objectName: "launchers.right"
                anchors.right: parent.right
                visible: row.contentX < row.contentWidth - row.width - 1
            }
        }
        Text {
            objectName: "nina.away"
            visible: orb.visible && orb.mood === "away"
            text: qsTr("Nina is away")
            color: Theme.muted
            font.pixelSize: Theme.px(14)
        }
        Orb {
            id: orb
            objectName: "orb"
            visible: !bar.layout.personaExpanded
            mood: bar.persona?.mood ?? ""
            onClicked: bar.host.restore()
        }
        Text {
            id: clock
            objectName: "clock"
            color: Theme.text
            font.pixelSize: Theme.px(16)
            text: Qt.formatTime(new Date(), "hh:mm")
            Timer {
                interval: 10000; running: true; repeat: true
                onTriggered: clock.text = Qt.formatTime(new Date(), "hh:mm")
            }
        }
    }
}
