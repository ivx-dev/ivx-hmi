import QtQuick

// Draws what its plugin tells, and says when it may be old.
Item {
    required property QtObject model
    property bool expandable: false  // as a card with a look of its own has them: there is no frame around it
    signal expand
    readonly property string shown: model.link + "|" + (model.state.state ?? "-") + "|" + (model.state.revision ?? "-")
    property string past: ""  // every value shown, for what lasts only a moment
    onShownChanged: past += shown + " "
    property string answered: ""
    property int answers: 0
    function answer(came, reply) { answers++; answered = came + " " + JSON.stringify(reply) }
    function send(operation, args) { return model.call(operation, args, answer) }

    Text {
        anchors.centerIn: parent
        text: parent.shown
        color: "#f2f2f2"
        opacity: model.available ? 1 : 0.5
        font.pixelSize: 16
    }
}
