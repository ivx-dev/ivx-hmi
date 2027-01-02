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
    property QtObject dials: null       // DialScreens.h: what the car's two dials need a person for; none (the same test): nothing
    property QtObject appearance: null  // Appearance.h: day or night; none (a test of the System UI alone): night

    // Every colour of the System UI is a role of the Theme's, in the palette of the mode.
    Binding { target: Theme; property: "mode"; value: window.appearance?.mode ?? "night" }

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
                    anchors.margins: whole ? 0 : Theme.gap
                    anchors.topMargin: 0
                    anchors.bottomMargin: whole ? 0 : Theme.px(12)
                    visible: false
                }
                Item {
                    objectName: "fullSlot"
                    property bool edge: false       // what is in it goes from edge to edge (plugin.yaml)
                    anchors.fill: parent
                    anchors.margins: edge ? 0 : Theme.gap
                    anchors.topMargin: 0
                    anchors.bottomMargin: edge ? 0 : Theme.px(12)
                    visible: false
                    clip: true
                }
                DialsNotice {
                    objectName: "dials.notice"
                    dials: window.dials
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: Theme.px(12)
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
        visible: window.layout.paneShown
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
        visible: window.layout.paneOver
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
        visible: window.layout.paneOver && !window.layout.personaExpanded
        x: window.layout.paneWidth - width - Theme.gap
        y: Theme.gap
        width: Theme.px(34)
        height: width
        mood: window.persona?.mood ?? ""
        onClicked: window.host.restore()
    }
}
