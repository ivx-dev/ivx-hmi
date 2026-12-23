import QtQuick as Q

// Things: {key, name, words, time, mark, on, warn}, all but key and name as wanted. `on`: the one
// that is, now. A thing is a row; with `tiles` as many beside each other as fit. The item of a
// thing has the list's objectName, a dot and its key.
Q.Flow {
    id: list
    property var items: []
    property bool tiles: false
    property bool choosable: true
    signal chosen(string key)
    readonly property int columns: tiles ? Math.max(1, Math.floor((width + spacing) / 248)) : 1
    width: parent?.width ?? 0
    spacing: tiles ? 8 : 0

    Q.Repeater {
        model: list.items
        Q.Rectangle {
            id: thing
            required property var modelData
            readonly property bool on: modelData.on ?? false
            objectName: list.objectName + "." + modelData.key
            enabled: list.choosable && list.enabled && !on
            opacity: list.enabled ? 1 : 0.5
            width: Math.floor((list.width - (list.columns - 1) * list.spacing) / list.columns)
            height: list.tiles ? 68 : 54
            radius: list.tiles ? 10 : 0
            color: on ? Look.accent : touch.pressed ? Look.pill : list.tiles ? Look.faint : "transparent"

            Q.Rectangle {
                visible: !list.tiles
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 1
                color: Look.faint
            }
            Q.Text {
                id: time
                anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                width: visible ? 62 : 0
                visible: text !== ""
                text: thing.modelData.time ?? ""
                textFormat: Q.Text.PlainText
                color: Look.note
                font.pixelSize: Look.small
            }
            Q.Column {
                anchors { left: time.right; right: mark.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                spacing: 2
                Q.Text {
                    width: parent.width
                    text: thing.modelData.name
                    textFormat: Q.Text.PlainText
                    color: Look.text
                    font.pixelSize: Look.normal
                    font.weight: Q.Font.DemiBold
                    elide: Q.Text.ElideRight
                }
                Q.Text {
                    width: parent.width
                    visible: text !== ""
                    text: thing.modelData.words ?? ""
                    textFormat: Q.Text.PlainText
                    color: thing.on ? Look.text : thing.modelData.warn ? Look.warn : Look.note
                    font.pixelSize: Look.small
                    elide: Q.Text.ElideRight
                }
            }
            Pill {
                id: mark
                anchors { right: parent.right; rightMargin: visible ? 12 : 0; verticalCenter: parent.verticalCenter }
                visible: text !== ""
                width: visible ? implicitWidth : 0
                text: thing.modelData.mark ?? ""
            }
            Q.MouseArea {
                id: touch
                anchors.fill: parent
                onClicked: list.chosen(thing.modelData.key)
            }
        }
    }
}
