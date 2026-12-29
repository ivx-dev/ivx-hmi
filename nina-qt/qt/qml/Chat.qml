// Chat: her conversation over her face as Nina Live's own screen draws it (nina-kiosk nina-card.js .chat, .b, .user,
// .nina, on shell.html, which has no Home Assistant theme): from just under her top bar down to her line or her bottom,
// the newest at the bottom and rising upwards, the older fading out over the top 35% of it; no frame, box or panel
// behind it, and no hard cut. Her words plain on her face, on the left; the person's on the right in Live's blue (the
// owner, 28 December 2026, of Live on his host: "her dialog doesn't have frame at all, it's just running from down up,
// and my responses have blue background, but there is no cut off like it in the Nina Qt. The dialog is just fading when
// it's reached almost 90% up to the screen"; in place of 21 December's "we use only lower part to show the dialog
// progress"). The desktop's and the car's alike. It scrolls within its part, back to the newest with each new line. Her
// cards that ask are in it too, where they were asked (ChoiceCard, Live's nina-choice.js).
import QtQuick
import QtQuick.Controls.Basic

ListView {
    id: chat
    objectName: "chat"
    model: Presenter.conversation
    clip: true
    // Live's own sizes (nina-card.js .chat, .b): 16 px, line height 1.35, padding 8 12, corners 20, at most 82% wide, gap 8.
    // The person's bubble Live's blue at 62% (#3b6ea5, color-mix 62% over her face); hers has none: on Live's own screen
    // her bubble's colour is a theme's variable no theme sets, and her words lie on her face as they are
    // its sizes' scale: 1, Live's own sizes, in the car too (ivx-controller, 24 December), while her face's other parts
    // are Live's times Theme.carScale. Its slide goes by what it measures, not by s (tst_car test_35, at both scales)
    property real s: 1
    // tapped: a tap on her conversation is a tap on her face (it lies over her face from her top bar down, and a view
    // that flicks keeps a press from her face's own TapHandler). A drag scrolls it; a press on a card's option is the card's
    signal tapped()
    TapHandler { objectName: "chat-tap"; onTapped: chat.tapped() }
    spacing: 8 * s
    boundsBehavior: Flickable.StopAtBounds
    // short: its lines at the bottom of its part (set a moment after, not bound: placing the view at an open card
    // makes the delegates that change contentHeight, and a bound margin loops on it)
    function margin() { topMargin = Math.max(0, height - contentHeight); }
    Component.onCompleted: margin()
    // the older lines fade out over its top 35%, as Live's mask-image (transparent 0 to #000 35%) over its .chat (flex 1,
    // her card's height from under her top row): a short conversation at the bottom is not faded
    readonly property real fade: height * 0.35
    // follow: kept at the newest as lines come and take their size, unless the person scrolled up to read
    property bool follow: true
    // asked: the newest open card of hers (-1: none). It need not be the newest line: her reply comes after it (her
    // real core, s-6cc9d47a). From its top to the newest line more than this part holds: its top is shown, the
    // question first, what came after it scrolled to
    readonly property int asked: {
        for (let i = count - 1; i >= 0; i--)
            if (model[i] && model[i].who === "card" && model[i].card.state === "open") return i;
        return -1;
    }
    function pinned() { // the open card whose top is shown, or -1: the newest line is
        if (asked < 0) return -1;
        const it = itemAtIndex(asked);
        return !it || originY + contentHeight - it.y > height ? asked : -1; // not drawn: far above, lines after it
    }
    // glide: the view moves to the newest line in a short slide, not a jump (the user, 27 December: on the Pi the
    // chat "just jumping" while her words came; the PC drew each word apart, the Pi a few at once). Her conversation
    // comes as a new list each time, so the view's own places are not kept across it (its lines are made again, and
    // where the lines above lie is estimated again): what is kept is what the eye saw, the newest line and where it
    // sat in her chat's part (seenIdx, seenTop), and the slide goes from there. The person's finger stops it, and
    // what they scroll to is not slid from; a far place (more than three of her chat's parts) is jumped to.
    // What slides is lag, how far the eye is from where the view is going (glideTo): a new piece of her words while a slide
    // runs (her words come faster than it lasts) adds its own move to what is left of it, and the slide goes on from where
    // the eye is. CONTROL: stopped and begun again from the new place, each word jumped by what was left (#13, the owner on
    // the VM, 28 December: "jumping in the car image").
    NumberAnimation { id: glide; target: chat; property: "lag"; to: 0; duration: 220; easing.type: Easing.OutQuad }
    readonly property bool gliding: glide.running
    property real lag: 0
    property real glideTo: 0
    onLagChanged: if (glide.running) contentY = glideTo - lag
    property int seenIdx: -1
    property real seenTop: 0
    function newest() {
        if (!follow) return; // the person scrolled meanwhile: a call queued before it does not take them back
        const running = glide.running, left = running ? lag : 0; // what the eye has not seen of the slide yet
        const k = pinned();
        if (k >= 0) positionViewAtIndex(k, ListView.Beginning);
        else positionViewAtEnd();
        const to = contentY;
        const b = seenIdx >= 0 && seenIdx < count ? itemAtIndex(seenIdx) : null;
        const moved = b ? seenTop - (b.y - to) : 0; // how far that line moved up, as the eye sees it
        const it = itemAtIndex(count - 1);
        seenIdx = it ? count - 1 : -1;
        seenTop = it ? it.y - to : 0;
        if (running && Math.abs(moved) < 1) { glideTo = to; contentY = to - lag; return; } // nothing new: the slide goes on
        glide.stop();
        const d = moved + left;
        if (!visible || Math.abs(d) < 1 || Math.abs(d) > 3 * height) return;
        glideTo = to;
        glide.from = d;
        lag = d;
        contentY = to - d;
        glide.start();
    }
    onMovementStarted: { glide.stop(); seenIdx = -1; }
    onMovementEnded: {
        seenIdx = -1;
        const k = pinned(), it = k >= 0 ? itemAtIndex(k) : null;
        follow = it ? Math.abs(contentY - it.y) < 1 : atYEnd;
    }
    onCountChanged: { follow = true; Qt.callLater(newest); }
    onContentHeightChanged: { Qt.callLater(margin); if (follow) Qt.callLater(newest); }
    onHeightChanged: { Qt.callLater(margin); if (follow) Qt.callLater(newest); }

    // styled: the person's words as Live draws them (nina-card.js bubble()): the utterances as the endpointer split
    // them, a thin cut between two; words still forming fainter and slanted (.seg.live: opacity .62, italic)
    function esc(x) { return String(x).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;"); }
    function styled(parts) {
        return parts.map(p => p.final ? esc(p.text) : "<i><font color=\"#9e" + String(Theme.text).slice(1) + "\">" + esc(p.text) + "</font></i>")
                    .join("&nbsp;<font color=\"#73" + String(Theme.text).slice(1) + "\">\u2502</font>&nbsp;");
    }
    // no dots while a hearing is open and no word of it has come (the user, 2026-12-27: "remove 3 dots"; Live's app shows
    // none either): her orb pulses then (TopBar.qml)

    delegate: Item {
        id: line
        required property var modelData
        required property int index
        readonly property bool mine: modelData.who === "you"
        readonly property bool note: modelData.who === "note" // her note, shown when her voice is off: centred, no bubble
        readonly property bool isCard: modelData.who === "card" // a card of hers that asks: the whole width
        objectName: (mine ? "you:" : note ? "note:" : isCard ? "choice:" : "nina:") + index
        readonly property string text: modelData.text // the probe's
        width: chat.width
        height: isCard ? (choice.item ? choice.item.height : 0) : bubble.height
        Loader {
            id: choice
            active: line.isCard
            width: line.width
            sourceComponent: ChoiceCard {
                width: line.width
                view: line.modelData.card
                more: !!line.modelData.more
                busy: line.modelData.busy || ""
                closedText: line.modelData.closed || ""
                s: chat.s
                fontSize: 16 * chat.s
            }
        }
        // under the fade (the top 35% of its part): fainter the higher, as Live's mask fades its pixels
        // Live: an open bubble .92, an aside's .55 (.b.live, .user.aside)
        readonly property real own: modelData.aside ? 0.55 : modelData.live ? 0.92 : 1
        // an open card is not faded: it is still asked. A closed one fades by its last line, how it was answered (taller
        // than the fade, by its top it was gone the moment it was answered: her real core, s-6cc9d47a)
        // a bubble taller than the fade (the news read out, in the car's 164 px of then) fades by its last lines too: by its top
        // the newest of all was gone, and the lines before it with it (the rehearsal on the image, 2026-12-24)
        readonly property real tall: isCard ? Math.min(height, 40 * chat.s) : Math.min(height, chat.fade) // what is measured
        readonly property real measured: y + height - tall
        opacity: isCard && modelData.card.state === "open" ? 1 : own * Math.max(0, Math.min(1, (measured - chat.contentY + tall * 0.5) / chat.fade))
        Rectangle {
            id: bubble
            visible: !line.isCard
            x: line.mine ? line.width - width : line.note ? (line.width - width) / 2 : 0
            readonly property real padX: 12 * chat.s
            readonly property real padY: 8 * chat.s
            readonly property real most: line.width * 0.82
            width: Math.min(words.implicitWidth + 2 * padX, most)
            height: words.implicitHeight + 2 * padY
            radius: 20 * chat.s
            // the person's in Live's blue; hers and her notes with no background, her words on her face
            color: line.mine ? Qt.rgba(59 / 255, 110 / 255, 165 / 255, 0.62) : "transparent"
            Label {
                id: words
                objectName: "text"
                x: bubble.padX; y: bubble.padY
                width: Math.min(implicitWidth, bubble.most - 2 * bubble.padX)
                font.pixelSize: 16 * chat.s * (line.note ? 0.9 : 1)
                font.italic: line.note || !!line.modelData.aside
                lineHeight: 1.35
                readonly property var parts: line.modelData.parts || []
                textFormat: parts.length ? Text.StyledText : Text.PlainText
                text: parts.length ? chat.styled(parts) : line.modelData.text
                color: line.note ? Theme.note : Theme.text
                wrapMode: Text.Wrap
                // on her face, whatever is there: a dark halo, as words on a picture have in the plugins' pages (live-look.js,
                // black at .65; ivx-hmi 7bc6db9); the person's have their bubble. Drawn with the words: no layer, no veil
                style: line.mine ? Text.Normal : Text.Outline
                styleColor: Qt.rgba(0, 0, 0, 0.65)
            }
        }
    }
}
