import QtQuick

// The service owns frequency. Keep the display conversion in the feature.
Item {
    required property QtObject model
    readonly property alias shown: frequency.text

    Text {
        id: frequency
        text: model.available ? (model.value / 1000000).toString() + " MHz" : qsTr("Unavailable")
    }
}
