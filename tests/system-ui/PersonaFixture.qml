import QtQuick

// A stand-in persona item for the System UI tests (the real one is Nina's
// CarPanel, in her own component). Fills whatever window it is given.
Rectangle {
    color: "#20242b"
    Text {
        anchors.centerIn: parent
        text: "Nina (persona fixture)"
        color: "#f07a3a"
        font.pixelSize: 16
    }
}
