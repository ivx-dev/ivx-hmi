import QtQuick as Q

// One of a few. `options`: words, or {key, text}. `value`: the key of the one that is.
Q.Flow {
    id: choice
    property var options: []
    property string value
    signal chosen(string key)
    width: parent ? parent.room ?? parent.width : 0
    spacing: Look.gap

    Q.Repeater {
        model: choice.options
        Button {
            required property var modelData
            readonly property string key: modelData.key ?? modelData
            objectName: choice.objectName + "." + key
            text: modelData.text ?? modelData
            ghost: key !== choice.value
            onPressed: if (ghost) choice.chosen(key)
        }
    }
}
