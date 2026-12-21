import QtQuick

// Home card: the same read-only projection as the panel, compact.
Item {
    required property QtObject model
    readonly property alias shown: frequency.text

    Column {
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 18
        spacing: 4
        Text {
            text: qsTr("Radio")
            color: "#9a9a9a"
            font.pixelSize: 13
        }
        Text {
            id: frequency
            text: model.available ? (model.value / 1000000).toString() + " MHz" : qsTr("No signal")
            color: "#f2f2f2"
            font.pixelSize: 24
            font.weight: Font.DemiBold
        }
    }
}
