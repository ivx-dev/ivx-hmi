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
    required property Q.Item content    // another one when its plugin has two faces and the room changes (Registry::give)
    property var simple                 // which of the two it is; undefined: it has one
    property list<string> scene         // the pictures of its ground, one after the other; none: plain
    property string cutAt               // of a card: where the picture is cut, "92% 55%" (CSS object-position)
    property bool compact: false        // Live's smallest card: no head, its icon and its words in one line; without a `line` its elements alone
    property bool page: false           // its content brings its own heads and grounds: the frame is seen only when something is wrong
    property bool headless: false       // its content has all the room while there is nothing to say: only the cross is over it
    property bool edge: false           // and then from edge to edge; in a pane the cross is at the bottom, for its upper corners may be taken
    property bool expandable: false     // a tap on the head, of a compact card on all of it
    property bool closable: false
    property bool foldable: false
    property bool configurable: false
    property bool cornered: false       // whoever placed it has signs of its own in the two upper corners: its head stands between them
    signal expand()
    signal close()
    signal fold()           // of a pane: away to the edge
    signal configure()
    signal restart()        // IVI Core's own: it asks the supervisor
    function take() { place.take() }    // its content is another one

    readonly property var cut: (kind === "card" && cutAt || "50% 30%").split(" ").map(part => parseFloat(part) / 100)
    readonly property bool small: kind === "card"
    // A/B (26 December 2026): a small card on Home has no picture, and a thin frame with round corners instead. To have the
    // pictures back: the line that is commented out here in place of the one under it, and `framed` false.
    // readonly property list<string> drawn: scene
    property list<string> drawn: small ? [] : scene
    readonly property bool framed: small
    readonly property bool here: model.available
    readonly property bool halted: !here && (model.link === "stopped" || model.link === "failed")
    readonly property string said: here ? content.line : model.link === "failed" ? qsTr("Stopped: it kept failing") : halted ? qsTr("Stopped")
        : model.link === "connecting" ? qsTr("Starting…") : qsTr("Not answering. This may be old.")
    readonly property bool marked: here && content.standIn
    readonly property bool bare: page && here && said === ""
    readonly property bool wordless: compact && !content.beside && content.line === "" && here
    readonly property bool inLine: compact && (content.beside || wordless)
    readonly property bool noHead: bare || headless && here && said === ""
    readonly property bool whole: bare || edge && noHead
    readonly property real sides: whole ? 0 : Look.px(compact ? 6 : 14)
    readonly property real ends: whole ? 0 : Look.px(compact ? 4 : noHead ? 6 : 12)
    readonly property real needed: content.contentHeight > (compact ? Look.px(16) : 1) ? content.contentHeight : 0     // else it is a page with nothing under its line
    readonly property bool upper: compact && content.over && needed > 0     // its content is over the line
    readonly property bool acts: compact && here && content.over && content.act !== null
    readonly property real row: Math.max(words.height, acts ? content.act.height : 0)   // the line and its button
    readonly property real above: upper ? ends : bare ? 0 : inLine || noHead ? ends : ends + (compact ? words.height : head.height) + (compact && !needed ? 0 : Look.px(compact ? 4 : 8))
    implicitHeight: Math.max(Look.px(compact ? 44 : 64), inLine ? Math.max(needed, wordless ? 0 : words.height) + 2 * ends : upper || acts && !needed ? (needed ? needed + Look.px(4) : 0) + row + 2 * ends : above + needed + ends)
    color: bare ? Look.clear : Look.ground
    radius: framed ? Look.cardRadius : 0
    clip: true
    Q.Rectangle {   // over the content: a page or a film in the card does not cover it
        objectName: frame.framed ? frame.plugin + ".edge" : ""
        anchors.fill: parent
        z: 4
        visible: frame.framed
        color: Look.clear
        radius: frame.radius
        border.color: Look.cardLine
    }

    // Its ground: one of Nina's scenes, the first picture and after a pause the next, held on the last.
    Q.Repeater {
        id: pictures
        property int shown: 0
        model: frame.drawn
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
        running: pictures.shown + 1 < frame.drawn.length
        interval: 4000
        repeat: true
        onTriggered: ++pictures.shown
    }
    // Over it the ground of the theme: only the upper edge is veiled, the picture stays whole in the middle, and its lower part
    // goes into the ground (Fade.qml); a form is read all over. The veils are the ground, seen through (Look's veil and form roles).
    Q.Rectangle {
        anchors.fill: parent
        visible: frame.drawn.length > 0 && !frame.bare
        gradient: frame.kind === "settings" ? form : edges
        Q.Gradient {
            id: edges
            Q.GradientStop { position: 0; color: Look.veilTop }
            Q.GradientStop { position: 0.28; color: Look.veilUpper }
            Q.GradientStop { position: 0.6; color: Look.veilMiddle }
            Q.GradientStop { position: 1; color: Look.veilMiddle }
        }
        Q.Gradient {
            id: form
            Q.GradientStop { position: 0; color: Look.formTop }
            Q.GradientStop { position: 0.45; color: Look.formMiddle }
            Q.GradientStop { position: 1; color: Look.formBottom }
        }
    }
    Fade {
        objectName: frame.plugin + ".fade"
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: parent.height * 0.4
        visible: frame.drawn.length > 0 && !frame.bare
    }

    Q.Item {
        id: head
        objectName: frame.plugin + ".head"
        visible: !frame.noHead
        x: frame.compact ? 0 : frame.sides
        y: frame.compact ? 0 : frame.ends
        z: 1
        width: parent.width - 2 * x
        height: frame.compact ? parent.height : Look.px(38)
        readonly property real corner: frame.cornered ? Look.px(38) : 0
        Q.Rectangle {
            id: round
            x: frame.compact ? Look.px(8) : head.corner
            y: frame.compact ? words.y + (words.height - height) / 2 : 0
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
        Tap {
            id: touch
            anchors.fill: parent
            enabled: frame.expandable
            onTapped: frame.expand()
        }
        Q.Row {
            id: buttons
            anchors { right: parent.right; rightMargin: head.corner; verticalCenter: parent.verticalCenter }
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
                objectName: frame.noHead ? "" : frame.plugin + ".fold"
                visible: frame.foldable
                width: Look.px(34)
                height: width
                ghost: true
                icon: "fold"
                onPressed: frame.fold()
            }
            Button {
                objectName: frame.noHead ? "" : frame.plugin + ".close"
                visible: frame.closable
                width: Look.px(34)
                height: width
                ghost: true
                icon: "close"
                onPressed: frame.close()
            }
        }
    }
    // Beside the cross; where that is at the bottom, in the corner across from it.
    Button {
        objectName: visible ? frame.plugin + ".fold" : ""
        visible: frame.noHead && frame.foldable
        x: cross.low ? 1 : cross.x - width - Look.px(6)
        y: cross.y
        z: 3
        width: cross.width
        height: width
        ghost: true
        icon: "fold"
        onPressed: frame.fold()
    }
    Button {
        id: cross
        objectName: visible ? frame.plugin + ".close" : ""
        readonly property bool low: frame.kind === "pane" && frame.whole
        visible: frame.noHead && frame.closable
        // Not by anchors: while they change from one edge to the other both hold for a moment, and it stays stretched between them.
        x: parent.width - width - (low ? 1 : Look.px(12) + head.corner)
        y: low ? parent.height - height - 1 : Look.px(12)
        z: 3
        width: Look.px(low ? 30 : 34)
        height: width
        ghost: true
        icon: "close"
        onPressed: frame.close()
    }
    Q.Item {
        id: place
        anchors {
            fill: parent
            leftMargin: frame.wordless ? Look.px(42) : frame.inLine ? parent.width - frame.sides - frame.content.across : frame.sides + (frame.noHead && !frame.whole ? head.corner : 0)     // its own head begins beside the sign
            rightMargin: frame.sides
            topMargin: frame.inLine ? Math.max(0, (parent.height - frame.needed) / 2) : frame.above
            bottomMargin: frame.upper ? frame.ends + frame.row + Look.px(4) : frame.ends
        }
        z: content.beside || frame.upper ? 2 : 0       // its buttons are over the head, which is the whole card
        visible: frame.here || !content.beside
        opacity: frame.compact && !frame.needed ? 0 : frame.here ? 1 : Look.off      // a page with nothing under its line was seen as a black bar after a film
        Q.MouseArea {   // a button that is off lets a finger through, and it would open the card
            anchors.fill: parent
            enabled: frame.content.beside
        }
        function take() {
            frame.content.parent = place
            frame.content.anchors.fill = place
        }
        Q.Component.onCompleted: take()
    }
    Q.Item {
        id: end
        anchors { right: parent.right; rightMargin: frame.sides }
        y: words.y + (words.height - height) / 2
        z: 2
        width: frame.acts ? frame.content.act.width : 0
        height: frame.acts ? frame.content.act.height : 0
        Q.Component.onCompleted: if (frame.content.act) frame.content.act.parent = end
    }
    Line {
        id: words
        objectName: frame.compact ? frame.plugin + ".line" : ""
        visible: frame.compact && !frame.wordless
        x: Look.px(42)
        y: frame.upper ? frame.ends + frame.needed + Look.px(4) + (frame.row - height) / 2 : frame.inLine || !frame.needed ? (parent.height - height) / 2 : frame.ends
        width: parent.width - x - frame.sides - (frame.inLine && frame.here ? Look.px(8) + place.width : frame.acts ? Look.px(8) + end.width : 0)
        name: frame.title
        text: frame.said
        marked: frame.marked
    }
}
