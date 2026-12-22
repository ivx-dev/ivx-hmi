import QtQuick

// Draws what the module answers, and says when it may be old.
Item {
    required property QtObject model
    readonly property string shown: model.link + "|" + (model.state.state ?? "-") + "|" + (model.state.revision ?? "-")
    property string past: ""  // every value shown, for what lasts only a moment
    onShownChanged: past += shown + " "
    property string answered: ""
    property int answers: 0
    function answer(status, body) { answers++; answered = status + " " + JSON.stringify(body) }
    function read(route) { return model.get(route, answer) }
    function send(route, body) { return model.post(route, body, answer) }

    Text {
        anchors.centerIn: parent
        text: parent.shown
        color: "#f2f2f2"
        opacity: model.available ? 1 : 0.5
        font.pixelSize: 16
    }
}
