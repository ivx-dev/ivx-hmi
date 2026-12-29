// Chat: her conversation over her face as Nina Live's own screen draws it (nina-kiosk nina-card.js .chat, .b, .user,
// .nina, on shell.html, which has no Home Assistant theme): from about 90% of her height (FaceView) down to her line or her
// bottom, the newest at the bottom and rising upwards, the older fading out on their way (seen); no frame, box or panel
// behind it, and no hard cut. Her words plain on her face, on the left; the person's on the right in Live's blue (the
// owner, 28 December 2026, of Live on his host: "her dialog doesn't have frame at all, it's just running from down up,
// and my responses have blue background, but there is no cut off like it in the Nina Qt. The dialog is just fading when
// it's reached almost 90% up to the screen"; in place of 21 December's "we use only lower part to show the dialog
// progress"). The desktop's and the car's alike. It scrolls within its part, back to the newest with each new line. Her
// cards that ask are in it too, where they were asked (ChoiceCard, Live's nina-choice.js).
//
// How it moves (the owner, 29 December 2026, on the car: the dialog "jumping, because of interleave"): a line has its place
// when it comes and is one delegate as long as it is there (Presenter.lines). To the eye a line only ever goes up, in a
// slide, as lines come and grow under it; none goes down. So:
// - a line takes its room bit by bit (its shown): the last one's comes in from the bottom (what is empty there at once: it
//   moves nothing), and one that grows with lines under it pushes up what is above it, not what is under it;
// - a line that gets shorter or is taken back (what was heard was her own voice) leaves its room empty: what is under it
//   comes up, else the next words fill it; what is above it stays.
// CONTROL: a list made again at each word, its view set to its end (until b10d917): all above a line that grew, was
// settled or went, jumped by its rows, up and down.
import QtQuick
import QtQuick.Controls.Basic

Flickable {
    id: chat
    objectName: "chat"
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
    readonly property real gap: 8 * s
    readonly property int count: lines.count
    function itemAtIndex(i) { return lines.itemAt(i); }
    boundsBehavior: Flickable.StopAtBounds
    flickableDirection: Flickable.VerticalFlick

    // The fade: Live's mask over its .chat (transparent at its top, whole 35% down), pixel by pixel; in a low area, where
    // 35% would take half of the few lines there are, a shorter part of it, so that they are read most of their way (the
    // owner, 29 December 2026: in the car "it completely disappears on the half of the Nina screen"). By the area's height,
    // not by whose it is: from 578 px up (the desktop's 734) it is Live's
    readonly property real fade: height * Math.min(0.35, height / 1650)
    // seen: how much is seen at this height of her chat's part. An open card is seen whole wherever it is: it is still asked
    // (chat.frag draws it). Not in a straight line but as her words have looked on the desk since their halo: letter and halo
    // drawn faint one over the other are seen twice, 1 - (1 - a)²; the owner holds that up as right (29 December 2026)
    function seen(y) { const a = along(y); return 1 - (1 - a) * (1 - a); }
    function along(y) { return Math.max(0, Math.min(1, y / fade)); }
    readonly property bool masks: GraphicsInfo.api !== GraphicsInfo.Software // the software renderer has no shader: each line whole (below)
    layer.enabled: masks && visible
    layer.effect: ShaderEffect {
        property real whole: chat.fade / chat.height
        property real cardFrom: chat.cardAt / chat.height
        property real cardTo: chat.cardTo / chat.height
        fragmentShader: "qrc:/qt/qml/Nina/shaders/chat.frag.qsb"
    }

    // asked: the newest open card of hers (-1: none). It need not be the newest line: her reply comes after it (her
    // real core, s-6cc9d47a). From its top to the newest line more than this part holds: its top is shown, the
    // question first, what came after it scrolled to. clear: what her host has over the top of this part (her bar)
    property int asked: -1
    property real clear: 0
    property bool pinned: false
    property real cardAt: 0
    property real cardTo: 0

    // follow: kept at the newest as lines come and take their size, unless the person scrolled up to read
    property bool follow: true
    // rest: where the view's top is going, in the lines' own measure (0: the first line's top; below 0: a short
    // conversation, at the bottom). behind: how far the eye still is from there, after a leap (a card answered, the
    // person's reading over): it slides. What a line's own coming and growing moves is slid by its shown
    property real rest: 0
    property real pad: 0           // above the first line, in a short conversation
    property real part: 0          // height, as last laid
    property real behind: 0
    NumberAnimation { id: glide; target: chat; property: "behind"; to: 0; easing.type: Easing.OutQuad; onFinished: chat.lay() }
    onBehindChanged: if (glide.running) lay()
    property int sliders: 0
    readonly property bool gliding: glide.running || sliders > 0
    property bool settling: true   // sizes are taken at once, not slid: a conversation just told, a new width, out of sight
    readonly property bool still: settling || !visible
    function slide(d) { return Math.max(220, 2.5 * Math.abs(d)); } // ms: 0.8 px a ms at most (at its start)

    // lay: every line in its place, and the view. The one place that says where anything is
    function lay() {
        if (part <= 0) return;
        let at = 0, card = null;
        for (let i = 0, it; it = lines.itemAt(i); i++) { // (while one goes, count is still one more)
            it.place = at + it.lead + it.space;
            at += it.lead + it.shown;
            if (i === asked) card = it;
        }
        const end = at - part; // the view's top, the newest line at its bottom
        const pin = !!card && at - card.place > part - clear;
        if (follow) {
            const to = pin ? card.place - clear : Math.max(end, rest);
            if (pin !== pinned || returning) leap(to - (contentY - pad));
            rest = to;
        }
        pinned = pin;
        returning = false;
        const top = follow ? rest - behind : contentY - pad;
        const p = Math.max(0, -top), whole = p + Math.max(at, rest + part, top + part);
        if (whole > contentHeight) contentHeight = whole; // first its room, then the view in it: out of its bounds it is put back
        for (let i = 0, it; it = lines.itemAt(i); i++) it.y = p + it.place;
        pad = p;
        contentY = p + top;
        contentHeight = whole;
        look();
    }
    property bool returning: false
    function leap(d) {
        glide.stop();
        behind = 0;
        if (still || Math.abs(d) < 1 || Math.abs(d) > 3 * height) return; // far: there at once
        behind = d;
        glide.from = d;
        glide.duration = slide(d);
        glide.start();
    }
    function ask() {
        let k = -1;
        for (let i = 0, it; it = lines.itemAt(i); i++) if (it.openCard) k = i;
        asked = k;
    }
    function look() { // the open card as it is seen, for the fade
        const it = asked >= 0 ? lines.itemAt(asked) : null;
        cardAt = it ? it.y - contentY : 0;
        cardTo = it ? cardAt + it.height : 0;
    }
    onContentYChanged: look()
    // grew: a line's room changed by d. With lines under it, those stay and what is above goes up
    function grew(it, d) {
        if (d > 0 && follow && !pinned && it.index < lines.count - 1) rest += d;
        lay();
    }
    function empty() { // the room at the bottom that lines which went or got shorter have left
        if (!follow || pinned || glide.running) return 0;
        let at = 0;
        for (let i = 0, it; it = lines.itemAt(i); i++) at += it.lead + it.shown;
        return Math.max(0, rest + part - at);
    }
    function settle() { // what still slides is there
        glide.stop();
        behind = 0;
        for (let i = 0, it; it = lines.itemAt(i); i++) it.settle();
    }
    function positionViewAtEnd() { contentY = contentHeight - height; }
    function afresh() { ask(); settle(); rest = -part; lay(); settling = false; }
    onVisibleChanged: { settle(); if (follow) rest = -part; lay(); }
    onHeightChanged: { rest += part - height; part = height; lay(); }
    onWidthChanged: { settling = true; Qt.callLater(afresh); }
    Connections {
        target: Presenter.lines
        function onModelAboutToBeReset() { chat.settling = true; }
        function onModelReset() { chat.follow = true; Qt.callLater(chat.afresh); }
    }
    // the person's finger: what slides stops where it is
    onMovementStarted: { follow = false; settle(); }
    onMovementEnded: {
        const it = pinned ? lines.itemAt(asked) : null;
        follow = it ? Math.abs(contentY + clear - it.y) < 1 : atYEnd;
        if (follow) rest = contentY - pad;
    }
    Component.onCompleted: { part = height; Qt.callLater(afresh); }

    // styled: the person's words as Live draws them (nina-card.js bubble()): the utterances as the endpointer split
    // them, a thin cut between two; words still forming fainter and slanted (.seg.live: opacity .62, italic)
    function esc(x) { return String(x).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;"); }
    function styled(parts) {
        return parts.map(p => p.final ? esc(p.text) : "<i><font color=\"#9e" + String(Theme.text).slice(1) + "\">" + esc(p.text) + "</font></i>")
                    .join("&nbsp;<font color=\"#73" + String(Theme.text).slice(1) + "\">\u2502</font>&nbsp;");
    }
    // no dots while a hearing is open and no word of it has come (the user, 2026-12-27: "remove 3 dots"; Live's app shows
    // none either): her orb pulses then (TopBar.qml)

    Repeater {
        id: lines
        model: Presenter.lines
        onItemAdded: (i, it) => { chat.ask(); it.come(); }
        onItemRemoved: (i, it) => {
            const room = it.lead + it.shown, under = lines.itemAt(i); // the one that was under it, now in its place
            it.gone();
            if (i === 0) { if (chat.follow) chat.rest -= room; else chat.contentY = Math.max(0, chat.contentY - room); } // the oldest let go: nothing else moves
            else if (under && under !== it) under.close(room);
            chat.ask();
            chat.lay();
        }
        delegate: Item {
            id: line
            required property var entry
            required property int index
            readonly property var modelData: entry
            readonly property bool mine: modelData.who === "you"
            readonly property bool note: modelData.who === "note" // her note, shown when her voice is off: centred, no bubble
            readonly property bool isCard: modelData.who === "card" // a card of hers that asks: the whole width
            objectName: (mine ? "you:" : note ? "note:" : isCard ? "choice:" : "nina:") + index
            readonly property string text: modelData.text // the probe's
            width: chat.width
            readonly property real whole: isCard ? (choice.item ? choice.item.height : 0) : bubble.height
            readonly property bool coming: shown < room - 0.5 && index < lines.count - 1 // with lines under it: not drawn over them
            height: coming ? Math.max(0, shown - space) : whole
            clip: coming
            // its room: a gap and itself. Her reply going on where words between were taken back: as one, no gap or padding
            readonly property real space: modelData.goesOn ? -2 * bubble.padY : chat.gap
            readonly property real room: Math.max(0, space + whole)
            property bool here: false
            property bool openCard: isCard && modelData.card.state === "open"
            onOpenCardChanged: if (here) { chat.ask(); chat.lay(); }
            property real shown: 0     // of its room, what is taken so far
            property real lead: 0      // above it, the room of a line that went, closing
            property real place: 0     // where it is in the lines' measure (Chat.lay)
            property real was: 0
            property real spaced: 0
            NumberAnimation { id: grow; target: line; property: "shown"; easing.type: Easing.OutQuad; onRunningChanged: chat.sliders += running ? 1 : -1 }
            NumberAnimation { id: shut; target: line; property: "lead"; to: 0; easing.type: Easing.OutQuad; onRunningChanged: chat.sliders += running ? 1 : -1 }
            onShownChanged: if (here) { const d = shown - was; was = shown; chat.grew(line, d); }
            onLeadChanged: if (here) chat.lay()
            onRoomChanged: if (here) take()
            function come() { here = true; if (!chat.follow) chat.follow = chat.returning = true; spaced = space; take(); chat.lay(); }
            function take() {
                const nearer = Math.max(0, spaced - space), d = room - shown; // nearer: to the line before it, which it goes on from
                spaced = space;
                grow.stop();
                // shorter: at once, its room above what is under it closing (after it: the lines' length never passes what it
                // was); far: at once
                if (chat.still || d > 3 * chat.height) shown = room;
                else if (d < 0) {
                    shown = room;
                    close(Math.min(nearer, -d));
                    const under = lines.itemAt(index + 1);
                    if (under) under.close(-d - Math.min(nearer, -d));
                }
                else if (d > 0) {
                    if (index === lines.count - 1) shown += Math.min(d, chat.empty());
                    if (shown >= room) return;
                    grow.from = shown; grow.to = room; grow.duration = chat.slide(room - shown); grow.start();
                }
            }
            function close(d) {
                if (chat.still || d <= 0) return;
                shut.stop();
                lead += d;
                shut.from = lead; shut.duration = chat.slide(lead); shut.start();
            }
            function settle() { grow.stop(); shut.stop(); lead = 0; shown = room; }
            function gone() { here = false; grow.stop(); shut.stop(); }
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
            // Live: an open bubble .92, an aside's .55 (.b.live, .user.aside)
            readonly property real own: modelData.aside ? 0.55 : modelData.live ? 0.92 : 1
            // no shader: the line is as faint as its middle would be, a tall one (the news read out; a card answered) as its last
            // lines, by the fade's length: it is the newest that is read
            readonly property real tall: Math.min(height, isCard ? 40 * chat.s : chat.fade)
            opacity: chat.masks || openCard ? (openCard ? 1 : own) : own * chat.along(y + height - tall / 2 - chat.contentY)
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
                Text { // her words' shadow: the same letters, black, a pixel lower and a pixel wider all round
                    objectName: "shadow"
                    visible: !line.mine
                    x: words.x; y: words.y + chat.s
                    width: words.width
                    font: words.font
                    lineHeight: words.lineHeight
                    textFormat: words.textFormat
                    text: visible ? words.text : ""
                    wrapMode: words.wrapMode
                    color: styleColor
                    style: Text.Outline
                    styleColor: Qt.rgba(0, 0, 0, 0.6)
                }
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
                    // on her face, whatever is there: a dark outline and the shadow under it, more than words on a picture have in
                    // the plugins' pages (black at .65; ivx-hmi 7bc6db9): on her light hair and face that was read poorly (the car's
                    // guest, 29 December 2026). No box; the person's have their bubble
                    style: line.mine ? Text.Normal : Text.Outline
                    styleColor: Qt.rgba(0, 0, 0, 0.85)
                }
            }
        }
    }
}
