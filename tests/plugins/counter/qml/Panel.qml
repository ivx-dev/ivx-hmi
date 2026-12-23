import QtQuick

Item {
    id: panel
    required property QtObject model
    Text {
        objectName: "counter.title"
        text: panel.model.available ? String(panel.model.state.count) : panel.model.link
    }
    Rectangle {
        objectName: "counter.play"
        y: 40
        width: 80
        height: 80
        MouseArea {
            anchors.fill: parent
            onClicked: panel.model.call("add", {more: 1})
        }
    }
}
