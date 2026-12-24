import QtQuick

// In the left pane: a box that shows how far it goes, and what it is told.
Rectangle {
    required property QtObject model
    signal close()      // as the cross of a Frame, and its fold sign
    signal fold()
    readonly property string shown: model.link + "|" + (model.state.state ?? "-") + "|" + (model.state.revision ?? "-")
    property string past: ""
    readonly property string seen: (model.folded ? "folded" : "open") + (visible ? "" : ",hidden")
    onSeenChanged: past += seen + " "
    color: "#2f6f8f"
    border { width: 4; color: "#ffd479" }
    Text {
        anchors.centerIn: parent
        text: parent.width + " x " + parent.height
        color: "#ffffff"
        font.pixelSize: 28
    }
}
