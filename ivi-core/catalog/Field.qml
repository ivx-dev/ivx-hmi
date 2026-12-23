import QtQuick as Q

// Text, a number or an address, typed. `changed` comes when the person has finished, and only
// for something new; what is being typed is kept when the state behind it changes.
Q.Rectangle {
    id: field
    property string value
    property string kind: "text"    // text, number, url, secret
    property string hint
    signal changed(string value)
    implicitWidth: Math.min(Look.px(300), parent?.room ?? Look.px(300))
    implicitHeight: Look.px(35)
    radius: Look.px(10)
    color: Look.field
    border.color: input.activeFocus ? Look.accent : Look.line
    opacity: enabled ? 1 : Look.off
    onValueChanged: if (!input.activeFocus) input.text = value
    Q.Component.onCompleted: input.text = value

    Q.TextInput {
        id: input
        objectName: field.objectName + ".input"
        anchors { fill: parent; leftMargin: Look.px(10); rightMargin: Look.px(10) }
        verticalAlignment: Q.TextInput.AlignVCenter
        clip: true
        color: Look.text
        selectionColor: Look.accent
        font.pixelSize: Look.px(16)
        echoMode: field.kind === "secret" ? Q.TextInput.Password : Q.TextInput.Normal
        inputMethodHints: field.kind === "number" ? Q.Qt.ImhFormattedNumbersOnly : field.kind === "url" ? Q.Qt.ImhUrlCharactersOnly : Q.Qt.ImhNone
        onAccepted: focus = false
        onEditingFinished: if (text !== field.value) field.changed(text)
    }
    Words {
        anchors.fill: input
        verticalAlignment: Q.Text.AlignVCenter
        visible: input.text === "" && !input.activeFocus
        text: field.hint
        color: Look.note
        font.pixelSize: Look.px(16)
        elide: Q.Text.ElideRight
    }
}
