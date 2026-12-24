import QtQuick as Q

// Live's card (nina-ui.js ha-card, .head; nina-domain-card.js), as IVI Core puts it around a plugin's Content.
// `implicitHeight` is what its content needs: a card on Home is that high. Whoever places it says what its head
// can do; where that leads is not the frame's.
Q.Rectangle {
    id: frame
    required property string plugin     // its name; begins the objectNames of the head
    required property string title
    required property string icon
    required property string kind       // card, full, settings
    required property Q.QtObject model
    required property Q.Item content
    property list<string> scene         // the pictures of its ground, one after the other; none: plain
    property string cutAt               // of a card: where the picture is cut, "92% 55%" (CSS object-position)
    property bool compact: false        // Live's smallest card: no head, its words alone, its icon in the corner
    property bool page: false           // its content brings its own heads and grounds: the frame is seen only when something is wrong
    property bool expandable: false     // a tap on the head, of a compact card on all of it
    property bool closable: false
    property bool configurable: false
    signal expand()
    signal close()
    signal configure()
    signal restart()        // IVI Core's own: it asks the supervisor

    readonly property var cut: (kind === "card" && cutAt || "50% 30%").split(" ").map(part => parseFloat(part) / 100)
    readonly property bool here: model.available
    readonly property bool halted: !here && (model.link === "stopped" || model.link === "failed")
    readonly property string said: here ? content.line : model.link === "failed" ? qsTr("Stopped: it kept failing") : halted ? qsTr("Stopped")
        : model.link === "connecting" ? qsTr("Starting…") : qsTr("Not answering. This may be old.")
    readonly property bool marked: here && content.standIn
    readonly property bool bare: page && here && said === ""
    readonly property real sides: bare ? 0 : Look.px(compact ? 6 : 14)
    readonly property real ends: bare ? 0 : Look.px(compact ? 4 : 12)
    readonly property real needed: content.contentHeight
    readonly property real above: bare ? 0 : ends + (compact ? Look.px(4) + words.height : head.height) + Look.px(compact ? 4 : 8)
    implicitHeight: Math.max(Look.px(64), above + needed + ends)
    color: bare ? "transparent" : Look.ground
    clip: true

    // Its ground: one of Nina's scenes, the first picture and after a pause the next, held on the last.
    Q.Repeater {
        id: pictures
        property int shown: 0
        model: frame.scene
        Q.Image {
            required property int index
            required property string modelData
            property real zoom: index === pictures.shown ? 1 : 1.06     // it settles slowly while it is shown
            readonly property real cover: Math.max(frame.width / 1122, frame.height / 1402) * zoom
            objectName: frame.plugin + ".scene." + index
            source: modelData
            asynchronous: true
            width: 1122 * cover
            height: 1402 * cover
            x: (frame.width - width) * frame.cut[0]
            y: (frame.height - height) * frame.cut[1]
            visible: !frame.bare
            opacity: index === pictures.shown ? 1 : 0
            Q.Behavior on zoom { Q.NumberAnimation { duration: 9000; easing.type: Q.Easing.OutQuad } }
            Q.Behavior on opacity { Q.NumberAnimation { duration: 1600; easing.type: Q.Easing.InOutQuad } }
        }
    }
    Q.Timer {
        running: pictures.shown + 1 < frame.scene.length
        interval: 4000
        repeat: true
        onTriggered: ++pictures.shown
    }
    Q.Rectangle {   // only the edges are darkened, the picture stays whole in the middle; a form is read all over
        anchors.fill: parent
        visible: frame.scene.length > 0 && !frame.bare
        gradient: frame.kind === "settings" ? form : edges
        Q.Gradient {
            id: edges
            Q.GradientStop { position: 0; color: Qt.rgba(10 / 255, 8 / 255, 7 / 255, 0.72) }
            Q.GradientStop { position: 0.28; color: Qt.rgba(10 / 255, 8 / 255, 7 / 255, 0.18) }
            Q.GradientStop { position: 0.6; color: Qt.rgba(10 / 255, 8 / 255, 7 / 255, 0.12) }
            Q.GradientStop { position: 1; color: Qt.rgba(10 / 255, 8 / 255, 7 / 255, 0.7) }
        }
        Q.Gradient {
            id: form
            Q.GradientStop { position: 0; color: Qt.rgba(10 / 255, 8 / 255, 7 / 255, 0.86) }
            Q.GradientStop { position: 0.45; color: Qt.rgba(10 / 255, 8 / 255, 7 / 255, 0.55) }
            Q.GradientStop { position: 1; color: Qt.rgba(10 / 255, 8 / 255, 7 / 255, 0.35) }
        }
    }

    Q.Item {
        id: head
        objectName: frame.plugin + ".head"
        visible: !frame.bare
        x: frame.compact ? 0 : frame.sides
        y: frame.compact ? 0 : frame.ends
        z: 1
        width: parent.width - 2 * x
        height: frame.compact ? parent.height : Look.px(38)
        Q.Rectangle {
            id: round
            x: frame.compact ? parent.width - width - Look.px(8) : 0
            y: frame.compact ? Look.px(6) : 0
            width: Look.px(frame.compact ? 26 : 38)
            height: width
            radius: width / 2
            color: touch.pressed ? Look.accent : Look.disc
            Symbol {
                anchors.centerIn: parent
                width: Look.px(frame.compact ? 16 : 24)
                kind: frame.icon
            }
        }
        Q.Column {
            visible: !frame.compact
            anchors { left: round.right; leftMargin: Look.px(10); right: buttons.left; rightMargin: Look.px(6); verticalCenter: parent.verticalCenter }
            Words {
                objectName: frame.plugin + ".name"
                width: parent.width
                text: frame.title
                font.pixelSize: Look.px(17.6)
                font.weight: Q.Font.DemiBold
                font.letterSpacing: 0.01 * Look.px(17.6)
                elide: Q.Text.ElideRight
            }
            Words {
                id: under
                objectName: frame.compact ? "" : frame.plugin + ".line"
                width: parent.width
                visible: text !== ""
                text: frame.said
                color: Look.second
                font.pixelSize: Look.px(13.6)
                elide: Q.Text.ElideRight
                Ground { objectName: frame.compact ? "" : frame.plugin + ".ground"; words: under; visible: frame.marked }
            }
        }
        Q.MouseArea {
            id: touch
            anchors.fill: parent
            enabled: frame.expandable
            onClicked: frame.expand()
        }
        Q.Row {
            id: buttons
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            visible: !frame.compact
            spacing: Look.px(6)
            Button {
                objectName: frame.plugin + ".start"
                visible: frame.halted
                height: Look.px(34)
                text: qsTr("Start again")
                onPressed: frame.restart()
            }
            Button {
                objectName: frame.plugin + ".configure"
                visible: frame.configurable
                width: Look.px(34)
                height: width
                ghost: true
                icon: "settings"
                onPressed: frame.configure()
            }
            Button {
                objectName: frame.plugin + ".close"
                visible: frame.closable
                width: Look.px(34)
                height: width
                ghost: true
                icon: "close"
                onPressed: frame.close()
            }
        }
    }
    Q.Item {
        id: place
        anchors {
            fill: parent
            leftMargin: frame.sides
            rightMargin: frame.compact ? Look.px(40) : frame.sides
            topMargin: frame.above
            bottomMargin: frame.ends
        }
        opacity: frame.here ? 1 : Look.off
        Q.Component.onCompleted: {
            frame.content.parent = place
            frame.content.anchors.fill = place
        }
    }
    Line {
        id: words
        objectName: frame.compact ? frame.plugin + ".line" : ""
        visible: frame.compact
        anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: frame.sides; rightMargin: Look.px(40); topMargin: frame.ends + Look.px(4) }
        name: frame.title
        text: frame.said
        marked: frame.marked
    }
}
