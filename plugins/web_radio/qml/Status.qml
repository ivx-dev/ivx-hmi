import QtQuick

// The state in a sign and a line. The words may come from outside: never markup.
Row {
    id: status
    required property QtObject radio
    readonly property alias text: line.text
    property alias lines: line.maximumLineCount
    spacing: 8

    Symbol {
        width: 18
        height: 18
        kind: status.radio.mood
        color: line.color
    }
    Text {
        id: line
        width: status.width - 26
        text: status.radio.line
        textFormat: Text.PlainText
        color: ["failed", "away"].includes(status.radio.mood) ? Look.wrong
             : status.radio.mood === "playing" ? Look.accent : Look.muted
        font.pixelSize: 14
        wrapMode: Text.Wrap
        maximumLineCount: 2
        elide: Text.ElideRight
    }
}
