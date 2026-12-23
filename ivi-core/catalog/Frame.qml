import QtQuick as Q

// What IVI Core puts around a plugin's Content: the same for every plugin. Whoever places it
// says what its head can do; where that leads is not the frame's.
Q.Rectangle {
    id: frame
    required property string plugin     // its name; begins the objectNames of the head
    required property string title
    required property string icon
    required property string kind       // card, full, settings
    required property Q.QtObject model
    required property Q.Item content
    property bool expandable: false     // a tap on the head
    property bool closable: false
    property bool configurable: false
    signal expand()
    signal close()
    signal configure()

    readonly property bool here: model.available
    color: Look.ground
    radius: kind === "card" ? 14 : 18
    clip: true

    Q.Item {
        id: head
        objectName: frame.plugin + ".head"
        x: 10
        y: 10
        width: parent.width - 20
        height: 34
        enabled: frame.expandable
        Q.Rectangle {
            id: round
            width: 34
            height: 34
            radius: 17
            color: "#61000000"
            Symbol {
                anchors.centerIn: parent
                width: 20
                height: 20
                kind: frame.icon
            }
        }
        Q.Column {
            anchors { left: round.right; leftMargin: 10; right: buttons.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
            Q.Text {
                objectName: frame.plugin + ".name"
                width: parent.width
                text: frame.title
                textFormat: Q.Text.PlainText
                color: Look.text
                font.pixelSize: Look.normal
                font.weight: Q.Font.DemiBold
                elide: Q.Text.ElideRight
            }
            Q.Text {
                objectName: frame.plugin + ".line"
                width: parent.width
                text: frame.here ? frame.content.line
                    : frame.model.link === "connecting" ? qsTr("Starting…") : qsTr("Not answering. This may be old.")
                textFormat: Q.Text.PlainText
                color: !frame.here && frame.model.link !== "connecting" || frame.here && frame.content.tone === "warn" ? Look.warn
                     : frame.here && frame.content.tone === "good" ? Look.accent : Look.second
                font.pixelSize: 13
                elide: Q.Text.ElideRight
            }
        }
        Q.MouseArea {
            anchors.fill: parent
            onClicked: frame.expand()
        }
        Q.Row {
            id: buttons
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            spacing: 6
            Button {
                objectName: frame.plugin + ".configure"
                visible: frame.configurable
                width: 44
                height: 44
                ghost: true
                icon: "settings"
                onPressed: frame.configure()
            }
            Button {
                objectName: frame.plugin + ".close"
                visible: frame.closable
                width: 44
                height: 44
                ghost: true
                icon: "close"
                onPressed: frame.close()
            }
        }
    }
    Q.Item {
        id: place
        anchors { left: parent.left; right: parent.right; top: head.bottom; bottom: parent.bottom; margins: 10; topMargin: frame.kind === "card" ? 6 : 14 }
        opacity: frame.here ? 1 : 0.5
        Q.Component.onCompleted: {
            frame.content.parent = place
            frame.content.anchors.fill = place
        }
    }
}
