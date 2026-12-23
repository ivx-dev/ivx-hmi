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
    required property QtObject audio

    width: 1280
    height: 400
    visible: true
    color: Theme.background
    title: "IVX System UI"

    RowLayout {
        anchors.fill: parent
        spacing: 0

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
                audio: window.audio
                persona: window.persona
                Layout.fillWidth: true
                Layout.preferredHeight: window.layout.topBarHeight
            }
            Item {
                objectName: "application"
                Layout.fillWidth: true
                Layout.fillHeight: true

                HomeGrid {
                    objectName: "home"
                    layout: window.layout
                    anchors.fill: parent
                    anchors.margins: Theme.gap
                    anchors.topMargin: 0
                    visible: true  // PresentationHost switches the two slots and verifies the result.
                }
                Rectangle {
                    objectName: "fullSlot"
                    anchors.fill: parent
                    anchors.margins: Theme.gap
                    anchors.topMargin: 0
                    visible: false
                    color: Theme.surface
                    radius: Theme.radius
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
}
