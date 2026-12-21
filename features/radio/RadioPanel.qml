import QtQuick

// The service owns frequency. Keep the display conversion in the feature.
Item {
    required property QtObject model
    readonly property alias shown: frequency.text

    Column {
        anchors.centerIn: parent
        spacing: 6
        Text {
            text: qsTr("Radio")
            color: "#9a9a9a"
            font.pixelSize: 16
        }
        Text {
            id: frequency
            text: model.available ? (model.value / 1000000).toString() + " MHz" : qsTr("Unavailable")
            color: "#f2f2f2"
            font.pixelSize: 44
            font.weight: Font.DemiBold
        }
    }
}
