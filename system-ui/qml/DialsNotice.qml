import QtQuick

// One line at the lower edge of the middle, over whatever is there, while the car's two dials need a person (DialScreens.h): a picture of
// the two, and what to do. It takes no place and holds nothing up. A tap puts it away.
Rectangle {
    id: notice
    required property QtObject dials    // DialScreens; none: a test of the System UI alone
    readonly property string ask: dials?.ask ?? ""
    readonly property bool known: ask === "settled"

    visible: ask !== ""
    width: line.width + Theme.px(32)
    height: Theme.px(44)
    radius: Theme.px(14)
    color: Theme.surface
    border { color: Theme.accent; width: Theme.px(1.5) }

    component Dial: Rectangle {
        property bool lit
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.px(22)
        height: width
        radius: width / 2
        color: lit ? Theme.accent : Theme.clear
        border { color: lit ? Theme.accent : Theme.muted; width: Theme.px(2) }
    }
    Row {
        id: line
        anchors.centerIn: parent
        spacing: Theme.px(8)
        Dial {
            objectName: "dials.left"
            lit: notice.ask === "press-left" || notice.known
        }
        Dial {
            objectName: "dials.right"
            lit: notice.known
        }
        Text {
            objectName: "dials.text"
            anchors.verticalCenter: parent.verticalCenter
            leftPadding: Theme.px(6)
            text: notice.ask === "press-left" ? qsTr("Press the left dial.")
                : notice.ask === "other-dial" ? qsTr("One dial is not known. Connect both.")
                : notice.ask === "one-name" ? qsTr("The dials have the same name. Neither works.")
                : notice.known ? qsTr("Thank you. Left and right are known now.") : ""
            textFormat: Text.PlainText
            color: Theme.text
            font.pixelSize: Theme.px(16)
        }
    }
    MouseArea {
        anchors.fill: parent
        onClicked: notice.dials.putAway()
    }
}
