import QtQuick

// The full presentation: what plays, and the stations to choose from.
Item {
    id: panel
    required property QtObject model
    readonly property Radio radio: Radio { model: panel.model }

    Column {
        id: side
        x: 24
        y: 24
        width: 280
        spacing: 12
        Text {
            objectName: "web-radio.title"
            width: parent.width
            text: panel.radio.title
            textFormat: Text.PlainText
            color: Look.text
            opacity: panel.radio.available ? 1 : 0.5
            font.pixelSize: 28
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Status {
            objectName: "web-radio.status"
            width: parent.width
            radio: panel.radio
            lines: 5
        }
    }
    Controls {
        anchors.left: side.left
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        radio: panel.radio
    }

    GridView {
        id: grid
        objectName: "web-radio.stations"
        anchors { left: side.right; leftMargin: 24; right: parent.right; rightMargin: 14; top: parent.top; topMargin: 24; bottom: parent.bottom; bottomMargin: 14 }
        clip: true
        cellWidth: Math.floor(width / Math.max(1, Math.floor(width / 190)))
        cellHeight: 82
        model: panel.radio.stations
        delegate: Item {
            id: cell
            required property var modelData
            readonly property bool on: panel.radio.active && panel.radio.station === modelData.id
            width: grid.cellWidth
            height: grid.cellHeight
            Rectangle {
                objectName: "web-radio.station." + cell.modelData.id
                anchors { fill: parent; rightMargin: 10; bottomMargin: 10 }
                radius: 10
                color: cell.on ? Look.accent : touch.pressed ? Look.line : Look.raised
                border.color: Look.line
                enabled: panel.radio.available && panel.radio.pending === "" && !cell.on
                opacity: panel.radio.available ? 1 : 0.5
                Column {
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 12 }
                    spacing: 3
                    Text {
                        width: parent.width
                        text: cell.modelData.name
                        textFormat: Text.PlainText
                        color: cell.on ? Look.ink : Look.text
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Text {
                        width: parent.width
                        text: cell.modelData.aside ? qsTr("gave no sound") : (cell.modelData.genre ?? "")
                        textFormat: Text.PlainText
                        color: cell.on ? Look.ink : cell.modelData.aside ? Look.wrong : Look.muted
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                }
                MouseArea {
                    id: touch
                    anchors.fill: parent
                    onClicked: panel.radio.play(cell.modelData.id)
                }
            }
        }
    }
}
