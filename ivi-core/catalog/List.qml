import QtQuick as Q

// Things: {key, name, words, time, mark, on, warn}, all but key and name as wanted. `on`: the one
// that is, now. A thing is a line of Live's list; with `tiles` a tile, as her stations: as many beside
// each other as fit. The item of a thing has the list's objectName, a dot and its key.
Q.Flow {
    id: list
    property var items: []
    property bool tiles: false
    property bool choosable: true
    signal chosen(string key)
    readonly property int columns: tiles ? Math.max(1, Math.floor((width + spacing) / (Look.px(118) + spacing))) : 1
    width: parent?.width ?? 0
    spacing: tiles ? Look.px(6) : 0

    Q.Repeater {
        model: list.items
        Q.Rectangle {
            id: thing
            required property var modelData
            readonly property bool on: modelData.on ?? false
            readonly property var _pictured: list.tiles || on || touch.pressed ? false : undefined      // a fill of its own; else what is around it says (Words.qml)
            objectName: list.objectName + "." + modelData.key
            enabled: list.choosable && list.enabled && !on
            opacity: list.enabled ? 1 : Look.off
            width: Math.floor((list.width - (list.columns - 1) * list.spacing) / list.columns)
            height: what.height + Look.px(14)
            radius: Look.px(10)
            color: on ? Look.tileOn : touch.pressed ? Look.pill : list.tiles ? Look.tile : Look.clear
            border { width: list.tiles && !on ? 1 : 0; color: Look.tileLine }

            Q.Rectangle {
                visible: !list.tiles && !thing.on && !touch.pressed     // a filled one has corners of its own
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 1
                color: Look.faint
            }
            Words {
                id: when
                anchors { left: parent.left; leftMargin: Look.px(9); top: what.top; topMargin: Look.px(2) }
                width: visible ? Look.px(56) : 0
                visible: !list.tiles && text !== ""
                text: thing.modelData.time ?? ""
                _ink: thing.on ? Look.accentText : Look.note
                font.pixelSize: Look.px(13.1)
                elide: Q.Text.ElideRight
            }
            Q.Column {
                id: what
                anchors { left: when.right; right: mark.left; rightMargin: Look.px(9); verticalCenter: parent.verticalCenter }
                spacing: Look.px(2)
                Words {    // on a tile the time is a line of its own
                    width: parent.width
                    visible: list.tiles && text !== ""
                    text: thing.modelData.time ?? ""
                    _ink: thing.on ? Look.accentText : Look.second
                    font.pixelSize: Look.px(11.3)
                }
                Words {
                    width: parent.width
                    text: thing.modelData.name
                    _ink: thing.on ? Look.accentText : Look.text
                    font.pixelSize: Look.px(list.tiles ? 13.8 : 16)
                    font.weight: Q.Font.DemiBold
                    wrapMode: list.tiles ? Q.Text.Wrap : Q.Text.NoWrap
                    maximumLineCount: list.tiles ? 2 : 1    // a tile is narrow, and names begin alike
                    elide: Q.Text.ElideRight
                }
                Words {
                    width: parent.width
                    visible: text !== ""
                    text: thing.modelData.words ?? ""
                    _ink: thing.on ? Look.accentText : thing.modelData.warn ? Look.warn : Look.second
                    _light: thing.modelData.warn ? Look.night.warn : Look.accentText
                    font.pixelSize: Look.px(list.tiles ? 11.3 : 14.1)
                    elide: Q.Text.ElideRight
                }
            }
            Pill {
                id: mark
                anchors { right: parent.right; rightMargin: visible ? Look.px(9) : 0; verticalCenter: parent.verticalCenter }
                visible: text !== ""
                width: visible ? implicitWidth : 0
                text: thing.modelData.mark ?? ""
            }
            Tap {
                id: touch
                anchors.fill: parent
                onTapped: list.chosen(thing.modelData.key)
            }
        }
    }
}
