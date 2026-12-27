import QtQuick as Q

// A state beside a name. `tone`: plain, good or warn.
Q.Rectangle {
    id: pill
    property string text
    property string tone
    implicitWidth: word.implicitWidth + Look.px(16)
    implicitHeight: word.implicitHeight + Look.px(2)
    radius: height / 2
    color: tone === "good" ? Look.good : Look.pill
    Words {
        id: word
        anchors.centerIn: parent
        text: pill.text
        color: pill.tone === "warn" ? Look.warn : pill.tone === "good" ? Look.goodText : Look.text
        font.pixelSize: Look.px(11.5)
    }
}
