import QtQuick
import QtQuick.Layouts

// The persistent System UI surface, 1280×400 (prototype §2 geometry fixture):
// a row of the main column (top bar over the application region) and, when
// expanded, Nina's panel. One surface; features attach into its regions.
Window {
    id: window
    required property QtObject host
    required property QtObject features
    required property QtObject layout
    required property QtObject persona

    width: 1280
    height: 400
    visible: true
    color: Theme.background
    title: "IVX System UI"

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Item {
            visible: window.layout.paneRoom > 0
            Layout.fillHeight: true
            Layout.preferredWidth: window.layout.paneRoom
        }
        ColumnLayout {
            objectName: "main"
            spacing: 0
            Layout.fillHeight: true
            Layout.preferredWidth: window.layout.application.width
            Layout.maximumWidth: window.layout.application.width

            TopBar {
                objectName: "topBar"
                host: window.host
                features: window.features
                layout: window.layout
                persona: window.persona
                Layout.fillWidth: true
                Layout.preferredHeight: window.layout.topBarHeight
            }
            Item {
                objectName: "application"
                Layout.fillWidth: true
                Layout.fillHeight: true

                Page {
                    objectName: "home"
                    marked: visible ? window.host.markedAt : Qt.rect(0, 0, 0, 0)
                    anchors.fill: parent
                    anchors.margins: Theme.gap
                    anchors.topMargin: 0
                    anchors.bottomMargin: Theme.px(12)
                    visible: true  // PresentationHost switches the two slots and verifies the result.
                }
                Page {
                    objectName: "settings"
                    marked: visible ? window.host.markedAt : Qt.rect(0, 0, 0, 0)
                    anchors.fill: parent
                    anchors.margins: Theme.gap
                    anchors.topMargin: 0
                    anchors.bottomMargin: Theme.px(12)
                    visible: false
                    PluginsCard {
                        features: window.features
                        host: window.host
                    }
                }
                Item {
                    objectName: "fullSlot"
                    anchors.fill: parent
                    anchors.margins: Theme.gap
                    anchors.topMargin: 0
                    anchors.bottomMargin: Theme.px(12)
                    visible: false
                    clip: true
                }
            }
        }
        PersonaPanel {
            objectName: "persona"
            persona: window.persona
            visible: window.layout.personaExpanded
            Layout.fillHeight: true
            Layout.preferredWidth: window.layout.personaWidth
        }
    }
    // The left pane (IVX-HMI 20.11a), from edge to edge; PresentationHost puts its occupant in.
    Rectangle {
        objectName: "pane"
        visible: window.layout.pane > 0
        width: window.layout.paneWidth
        height: parent.height
        color: Theme.background
        clip: true
        MouseArea { anchors.fill: parent }  // at its largest the middle is under it
    }
    // Over the middle it hides the top bar: Home, and Nina while she is small, are two signs in its upper corners, within 100 by 60.
    // An occupant that may have nothing over it (a film) leaves them free.
    Rectangle {
        objectName: "pane.home"
        visible: window.layout.pane === 2
        x: Theme.gap
        y: Theme.gap
        width: Theme.px(34)
        height: width
        radius: height / 2
        color: Theme.background     // whatever is under it
        Icon {
            anchors.centerIn: parent
            width: Theme.px(18)
            height: Theme.px(18)
            name: "home"
            color: Theme.text
        }
        MouseArea { anchors.fill: parent; onClicked: window.host.paneStep(-1) }  // the middle is there again
    }
    Orb {
        objectName: "pane.nina"
        visible: window.layout.pane === 2 && !window.layout.personaExpanded
        x: window.layout.paneWidth - width - Theme.gap
        y: Theme.gap
        width: Theme.px(34)
        height: width
        mood: window.persona?.mood ?? ""
        onClicked: window.host.restore()
    }
}
