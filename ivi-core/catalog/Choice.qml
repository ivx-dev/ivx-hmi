import QtQuick as Q

// One of a few, each a round mark with its words. `options`: words, or {key, text}. `value`: the key of the one that is.
Q.Flow {
    id: choice
    property var options: []
    property string value
    signal chosen(string key)
    width: parent ? parent.room ?? parent.width : 0
    spacing: Look.px(14)
    opacity: enabled ? 1 : Look.off

    Q.Repeater {
        model: choice.options
        Q.Item {
            id: one
            required property var modelData
            readonly property string key: modelData.key ?? modelData
            readonly property bool on: key === choice.value
            objectName: choice.objectName + "." + key
            function use() { if (!on) choice.chosen(key) }
            implicitWidth: mark.width + Look.px(6) + words.implicitWidth
            implicitHeight: Look.px(35)
            Q.Rectangle {
                id: mark
                anchors.verticalCenter: parent.verticalCenter
                width: Look.px(16)
                height: width
                radius: width / 2
                color: Look.clear
                border { width: Look.px(1.6); color: one.on ? Look.accent : words._pictured ? words._light : Look.note }
                Q.Rectangle {
                    visible: one.on
                    anchors.centerIn: parent
                    width: parent.width / 2
                    height: width
                    radius: width / 2
                    color: Look.accent
                }
            }
            Words {
                id: words
                anchors { left: mark.right; leftMargin: Look.px(6); verticalCenter: parent.verticalCenter }
                text: one.modelData.text ?? one.modelData
                font.pixelSize: Look.px(16)
            }
            Q.MouseArea {
                anchors.fill: parent
                onClicked: one.use()
            }
        }
    }
}
