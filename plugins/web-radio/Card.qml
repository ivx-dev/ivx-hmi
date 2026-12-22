import QtQuick

// Home: what plays, and its controls.
Item {
    id: card
    required property QtObject model
    readonly property Radio radio: Radio { model: card.model }

    Column {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 6
        Text {
            objectName: "web-radio.title"
            width: parent.width
            text: card.radio.title
            textFormat: Text.PlainText
            color: Look.text
            opacity: card.radio.available ? 1 : 0.5
            font.pixelSize: 20
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Status {
            objectName: "web-radio.status"
            width: parent.width
            radio: card.radio
        }
    }
    Controls {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 16
        radio: card.radio
    }
}
