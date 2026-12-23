import QtQuick as Q

// A state beside a name. `tone`: plain, good or warn.
Q.Rectangle {
    id: pill
    property string text
    property string tone
    implicitWidth: word.implicitWidth + 18
    implicitHeight: 24
    radius: 12
    color: tone === "good" ? Look.good : Look.pill
    Q.Text {
        id: word
        anchors.centerIn: parent
        text: pill.text
        textFormat: Q.Text.PlainText
        color: pill.tone === "warn" ? Look.warn : Look.text
        font.pixelSize: 13
    }
}
