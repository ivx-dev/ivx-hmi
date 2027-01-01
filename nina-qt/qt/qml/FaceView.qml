// FaceView: her face, the whole panel (nina-card.js upright): her persona's face (its frames: neutral, talking while she
// speaks, a blink now and then, her head's drift over its depth map; her dark ground and her orb where the frames can't be
// read), what the person said and her answer from under her top bar down, newest at the bottom (Chat), with a line to
// write to her; the card her screen shows open over her lower half (a tool's, the stage) and the glyphs of the others on
// the edge (Glyphs).
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: face
    objectName: "view-nina"
    property real topInset: 56                 // her top bar, over her face
    // The part of a film that is always seen, in fractions of the film: the person's head, from the hair to the chin.
    // Nina Live's persons carry no focus point of their own; they are drawn to one frame (896×1120, the head in the middle
    // near the top), and this holds each of them: their hair reaches from 0 (Elio) to 9% down, their chins to 64%
    property rect head: Qt.rect(0.2, 0, 0.6, 0.68)
    // car: her panel in a car's System UI (CarPanel): compact, her voice the way in: no glyphs (the System UI has its
    // own controls), no typing, no profile's setup; more of her conversation
    property bool car: false
    property real bottomInset: 0                       // what her host has over her lowest edge: her words end above it
    // tapped: her face tapped, where her words lie on it too: her host's to say (CarPanel). Over her words it is her
    // chat's (Chat's tapped): a view that flicks keeps a press from her face's own handler, or shares it with it, as the
    // view's own handlers are; so her face's counts only off her chat, and a tap is told once
    signal tapped()
    TapHandler {
        objectName: "face-tap"
        onTapped: (ep) => { if (!chat.visible || !chat.contains(chat.mapFromItem(null, ep.scenePosition))) face.tapped(); }
    }
    readonly property real glyphRoom: car ? 0 : 52                     // the desktop's glyphs: on her right
    readonly property real carGlyphRoom: car && carGlyphs.keys.length > 0 ? carGlyphs.width + 4 : 0 // the car's: on her left
    readonly property real s: car ? Theme.carScale : 1
    readonly property real underBar: topInset + 10 * s // Live's gap under her top row
    readonly property var screen: Presenter.screen
    readonly property var openGuest: screen.guests.find(g => g.key === screen.openGuest) || null
    readonly property bool stageOpen: !!screen.stage.what && !screen.stage.min

    // her look: one of her personas' faces (nina-card.js: the day's, until her panel tells her mood's)
    readonly property var personas: ["graphite", "contact", "inkblue", "booth", "snapshot", "sketch", "tinted", "porcelain"]
    // the look of a day, by the LOCAL date of this screen as Live's (nina-card.js): the process's own zone (TZ, else the
    // machine's /etc/localtime); a machine with none counts in UTC, and then her look turns at UTC's midnight
    function lookOn(d) {
        const day = Math.floor((d - new Date(d.getFullYear(), 0, 0)) / 864e5);
        return personas[(day * 7 + d.getFullYear()) % personas.length];
    }
    // the look she should have: her mood's when her panel tells one that is here, else the day's
    readonly property string wanted: personas.indexOf(Presenter.look) >= 0 ? Presenter.look : lookOn(new Date())
    // the look that is up; empty: none yet (her orb). As Live changes it (nina-card.js swap): her face goes out, the new one
    // comes in once it is loaded. She may be speaking: her mouth goes on over it. One just put up stays holdMs, so that two
    // moods in a row are one change; her first waits for her panel, firstMs at most, so that it is not the day's and then hers; in
    // the car it does not wait: whoever gets in sees a face at once, and her mood's comes over it when her core is up
    property string persona: ""
    property double personaAt: 0
    property bool swapping: false
    property real fade: 1
    property int fadeMs: 900
    property int holdMs: 4000
    property int firstMs: car ? 0 : 8000
    property bool told: Presenter.told // her panel has said how she is
    property bool waited: false
    onWantedChanged: dress()
    onStandInDirChanged: dress()
    onVisibleChanged: dress()
    Component.onCompleted: dress()
    onToldChanged: dress()
    Behavior on fade { NumberAnimation { duration: face.fadeMs; easing.type: Easing.InOutQuad } }
    Timer { interval: face.firstMs; running: face.firstMs > 0 && !face.told && face.persona === ""; onTriggered: { face.waited = true; face.dress(); } }
    Timer { id: hold; onTriggered: face.dress() }
    Timer { id: out; interval: face.fadeMs; onTriggered: { face.put(); back.restart(); if (base.status === Image.Ready) face.shown(); } }
    Timer { id: back; interval: 3000; onTriggered: face.shown() } // one that does not load does not keep her away
    function put() { persona = wanted; personaAt = Date.now(); }
    function shown() {
        if (!swapping || out.running) return;
        back.stop();
        swapping = false; fade = 1;
        dress(); // her mood changed again meanwhile
    }
    function dress() {
        if (swapping || persona === wanted) return;
        if (persona === "" && !told && !waited && firstMs > 0) return;
        if (persona === "" || standInDir !== "" || !visible || base.status !== Image.Ready) { put(); return; } // nobody sees it change
        const wait = personaAt + holdMs - Date.now();
        if (wait > 0) { hold.interval = wait; hold.restart(); return; }
        swapping = true; fade = 0;
        out.restart();
    }
    // who stands in for her now (a persona package: her core says its face's folder on this machine and the name it is
    // called by): its frames, the same six; she herself: her own look
    readonly property string standInFace: Presenter.standIn.face || ""
    readonly property string herName: Presenter.standIn.said || "Nina"
    // a stand-in with no folder named (a desktop's core, Live's: its face is her panel's, /personas/NAME/face/, as Live's
    // card loads it): its frames from her panel's web; where they do not load (none there), her own look, as Live's
    readonly property string panelWeb: {
        const w = String(Presenter.panel.web || "");
        return w === "" || w.startsWith("unix:") ? "" : w.indexOf("://") >= 0 ? w : "http://" + w;
    }
    property string noFace: "" // the stand-in whose face her panel did not give
    readonly property string standInDir: standInFace !== "" ? "file://" + standInFace.replace(/\/?$/, "/")
        : Presenter.standIn.name && panelWeb !== "" && noFace !== Presenter.standIn.name
            ? panelWeb + "/personas/" + encodeURIComponent(Presenter.standIn.name) + "/face/" : ""
    function frame(name) {
        if (standInDir) return standInDir + name + ".webp";
        if (persona === "") return "";
        return Presenter.assets.toString().replace(/\/?$/, "/") + "personas/" + persona + "/" + name + ".webp";
    }

    Rectangle {
        anchors.fill: parent
        color: face.scheme ? face.schemeGround : Theme.ground
        Behavior on color { ColorAnimation { duration: 600 } } // as the System UI's own day and night (Theme.qml's fade)
    }
    Rectangle { // her orb, large, while her face loads or where it can't be read
        visible: base.status !== Image.Ready && !face.swapping
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -parent.height * 0.12
        width: Math.min(parent.width, parent.height) * 0.42; height: width; radius: width / 2
        gradient: Gradient {
            GradientStop { position: 0; color: "#ffd9a8" }
            GradientStop { position: 1; color: "#c96f2e" }
        }
        opacity: Presenter.status.awake ? 0.9 : 0.45
    }

    // Her face (nina-card.js face, animate, gl3d), natively: five frames drawn as edits of one portrait that differ only at
    // the mouth and the eyes; the base never leaves, an overlay's weight eases in and out (70 ms the mouth, 110 the eyes,
    // 400 the smile). While she speaks her mouth cycles at random (no lip sync), she blinks every few seconds, and her
    // head turns a little: a grid over her face whose points her depth map moves, her nose more than her hair, the room
    // and her shoulders not at all (face.vert, face.frag). Asleep, her eyes settle closed and the drawing rests until she
    // wakes. After a reply she may smile. With her voice off, her face "speaks" her written reply as long as saying it
    // would take. No depth map, or no shader (Qt's software renderer): the frames crossfade and sway as the CSS face.
    readonly property var st: Presenter.status
    // She rests as Live's still screen does (nina-card.js, still): not awake is asleep, though her mind's link stays open to
    // hear her name, unless she speaks or replies (a note told asleep). On a desk as in the car: one code, the car's
    // stillness in Nina Qt too (the user, 27 December 2026; before it a desk rested only with her mind away).
    readonly property bool asleep: !st.awake && !st.speaking && !st.replying

    // The scheme (a prototype, 31 December 2026, the owner: "first we see how it works in Nina Qt"): her face lit into
    // the screen's own colours, Solarized light by day and dark by night as the car's System UI has them, in place of
    // her dark ground and veil. In the car always (the System UI's day or night; dark until one is heard), on a desk with
    // --look day|night; --look none draws her as before (to compare).
    // Her light follows her state as FSTTM tells it (asleep, awake, listening, thinking, speaking), at once, as the
    // veil did: rim and glow lower and her picture darker asleep.
    readonly property bool lookOff: typeof NinaLookOff !== "undefined" && NinaLookOff
    readonly property string scheme: lookOff ? ""
        : Presenter.screenMode === "day" || Presenter.screenMode === "night" ? Presenter.screenMode
        : car ? "night" : ""
    readonly property bool day: scheme === "day"
    readonly property color schemeGround: day ? Theme.carDay : Theme.carNight
    // the text straight on her picture by day: Solarized's dark text on its light ground; else white as before
    readonly property color ink: day ? Theme.carDayInk : "white"
    readonly property real border: !scheme ? 0 : car ? 8 * s : 18         // the scheme's margin round her picture
    // her light, each value one plain choice of day or night, asleep or awake: never a script object, which a car's Qt
    // read before it was made, and her face stayed black (ivx-image and revisor, 31 Dec, on the owner's VM). Through a
    // dialogue the same; asleep a little dimmer, as the veil made her.
    readonly property color rimColor: day ? "#ffd6a0" : "#85e8e3"
    readonly property color glowColor: day ? "#ffbd80" : "#167c83"
    readonly property real rimIntensity: (day ? 0.35 : 0.45) * (asleep ? 0.15 : 0.45) / 0.45
    readonly property real glowAmount: asleep ? 0.10 : 0.35
    readonly property real shadowOpacity: day ? 0.22 : 0.12
    readonly property real awakeExposure: day ? 1.00 : 0.78
    readonly property real exposure: awakeExposure * (asleep ? 0.65 : 1.00)
    // Asleep and her eyes closed: a still picture. No timer runs and nothing is drawn until she wakes.
    property bool rests: false
    readonly property bool moves: motion.running || blinker.running || mouther.running || blinkOff.running || blinkAgain.running || smileOff.running
    // her mind cannot be reached (no key yet): her words for it (her status's unreachable), in place of the invitation
    readonly property string unreachable: !st.mind && st.unreachable ? String(st.unreachable) : ""
    readonly property bool lean: !!st.hearing && !st.speaking        // she listens: her head leans in
    property double talkUntil: 0
    property string lastSaid: ""
    Connections {
        target: Presenter
        function onSaidChanged() {
            if (Presenter.said === face.lastSaid) return;
            face.lastSaid = Presenter.said;
            if (Presenter.prefs.voice === false && Presenter.said)
                face.talkUntil = Math.max(face.talkUntil, Date.now() + Math.min(20000, 600 + Presenter.said.length * 65));
        }
        function onStatusChanged() { if (!face.asleep) motion.wake(); }
    }
    // targets (0 or 1) her timers set; weights eased towards them each frame
    property real tTalkA: 0; property real tTalkB: 0; property real tBlink: 0; property real tSmile: 0
    property real wTalkA: 0; property real wTalkB: 0; property real wBlink: 0; property real wSmile: 0
    property real ox: 0; property real oy: 0; property real zoom: 1.05
    // her head toward the person speaking (nina-live's nina-card lean, 31 Dec): the turn leads (a spring, about half a
    // second), the lean follows it and settles softly about a second after; a small angle is mostly turn. -1..1 and speeds.
    property real mvX: 0; property real mvVX: 0; property real mvT: 0; property real mvVT: 0
    property real tilt: 0
    // her drift's own clock and its eased parts: its phase advances by its speed, never jumps when the speed changes, and
    // its strength and her listening lean ease, so no change of her state moves her head in one step (the owner, 31 Dec,
    // on the VM: "she's jerking the head ... like she's skipping some steps")
    property real phase: 0; property real driftAmp: 0.025; property real leanX: 0
    // Where she looks, by the floor (FSTTM) and the side (the owner, 31 Dec: "If I say something to somebody, I turn head
    // toward the person and then a bit half turn waiting for the reply. But if I listen to the person, I just half
    // turn."): she speaks (SYSTEM): full toward the person; she has spoken (FREEs): half, waiting for the reply; she
    // listens (USER, FREEu, BOTHs, BOTHu): half; asleep: the middle. The side is where the person who spoke is, taken
    // only from a clear direction over their utterance, else the last one kept. Her look is her view's alone: it tells
    // her rules nothing, and a turn to the passenger never makes the passenger the driver.
    // held: ms in this floor. The dialogue finished (FREEs, FREEu) she waits half turned a few seconds, then looks
    // forward; asleep (her attention's timeout) her sleep posture, the middle
    readonly property int waitMs: 4000
    function turnBy(floor, asleep, held) {
        if (asleep) return 0;
        if (floor === "SYSTEM") return 1;
        if (floor === "USER" || floor === "BOTHs" || floor === "BOTHu") return 0.5;
        if (floor === "FREEs" || floor === "FREEu") return held < waitMs ? 0.5 : 0;
        return 0;
    }
    // the utterance's readings (-1 left .. 1 right as one faces her): n of them, their sum, how many on each side; a side
    // only when enough of them, their mean well off the middle and most of them on its side; else 0: keep the last
    function sideOf(n, sum, left, right) {
        if (n < 6) return 0;
        const mean = sum / n, most = Math.max(left, right) / Math.max(1, left + right);
        return Math.abs(mean) >= 0.3 && most >= 0.75 ? (mean > 0 ? 1 : -1) : 0;
    }
    property int side: 0                       // -1 left, 1 right, 0 none yet: the middle
    property int dirN: 0; property real dirSum: 0; property int dirLeft: 0; property int dirRight: 0
    readonly property string floor: st.floor || ""
    property double floorAt: Date.now()
    onFloorChanged: floorAt = Date.now()
    // a look to show it (--look-sweep): the driver's turn on the right (she listens half, speaks full, waits half),
    // the middle, the passenger's on the left, again
    readonly property bool sweep: typeof NinaLookSweep !== "undefined" && NinaLookSweep
    property double sweepFrom: Date.now()
    function sweepAt(t) {
        const p = (t % 20500) / 1000;
        return p < 1.5 ? 0 : p < 4 ? 0.5 : p < 7 ? 1 : p < 9.5 ? 0.5 : p < 11 ? 0 : p < 13.5 ? -0.5 : p < 16.5 ? -1 : p < 19 ? -0.5 : 0;
    }
    property real turnGain: 2.2 // her head's turn per unit of drift (face.vert): her nose ~2.5% of the window at most
    property bool wasSpeaking: false
    function talking() { return !!st.speaking || Date.now() < talkUntil; }
    // her senses (the app's Senses, from this machine's sound; none in the tests): her voice's loudness as it plays,
    // her mouth open by it (lip sync: closed, talk-a, talk-b, the wider); where the person speaking is, her head turned
    // to them while they speak and for a while after (the user, 2026-12-21: "gazing towards the speaker")
    readonly property var senses: typeof Senses !== "undefined" ? Senses : null
    property real voice: 0; property double voiceAt: 0
    property real gaze: 0; property double gazeAt: 0
    function synced() { return Date.now() - voiceAt < 200; }
    readonly property bool speaks: !!st.speaking && Presenter.prefs.voice !== false && !st.aside
    onSpeaksChanged: if (senses) senses.speaking(speaks)
    readonly property bool hears: !!st.hearing && !st.speaking
    onHearsChanged: {
        if (senses) senses.listening(hears);
        if (hears) { dirN = 0; dirSum = 0; dirLeft = 0; dirRight = 0; }   // a new utterance: its own side
    }
    Connections {
        target: face.senses
        ignoreUnknownSignals: true
        function onVoice(l) { face.voice = l; face.voiceAt = Date.now(); }
        function onHeard(x) {
            face.gaze += (x - face.gaze) * 0.4; face.gazeAt = Date.now();
            if (!face.hears) return;   // only the person's utterance chooses her side
            face.dirN++; face.dirSum += x; if (x <= -0.1) face.dirLeft++; else if (x >= 0.1) face.dirRight++;
            const s = face.sideOf(face.dirN, face.dirSum, face.dirLeft, face.dirRight);
            if (s) face.side = s;
            if (!face.asleep) motion.wake();
        }
    }
    onAsleepChanged: {
        tBlink = asleep ? 1 : 0;
        if (asleep) { tTalkA = 0; tTalkB = 0; tSmile = 0; wasSpeaking = false; talkUntil = 0; smileOff.stop(); blinkOff.stop(); blinkAgain.stop(); }
        motion.wake();
    }

    Timer { // her blinks: every 2.5–6.3 s awake, now and then a double one
        id: blinker
        interval: 1500; repeat: false; running: face.visible && base.status === Image.Ready && !face.asleep
        onTriggered: {
            if (!face.asleep) {
                face.tBlink = 1; blinkOff.start();
                if (Math.random() < 0.15) blinkAgain.start();
            }
            interval = 2500 + Math.random() * 3800; restart();
        }
    }
    Timer { id: blinkOff; interval: 120; onTriggered: face.tBlink = face.asleep ? 1 : 0 }
    Timer { id: blinkAgain; interval: 300; onTriggered: { face.tBlink = 1; blinkOff.interval = 110; blinkOff.start(); } }
    Timer { // her mouth while she speaks: a or b or closed, at random every 85–180 ms; after, maybe a smile
        id: mouther
        interval: 120; repeat: false; running: face.visible && base.status === Image.Ready && !face.asleep
        onTriggered: {
            if (face.talking() && face.synced()) { // by her voice: opening with its loudness
                const o = face.voice, c = (v) => Math.max(0, Math.min(1, v));
                face.tTalkA = c((o - 0.12) / 0.25) * (1 - c((o - 0.5) / 0.3)); face.tTalkB = 0.7 * c((o - 0.45) / 0.35); // the wide frame never whole (the user: "opened too much")
                face.wasSpeaking = true; motion.wake();
                interval = 40;
            } else if (face.talking()) { // no voice to follow (written, or no senses): at random
                const r = Math.random();
                face.tTalkA = r < 0.4 ? 1 : 0; face.tTalkB = r >= 0.4 && r < 0.75 ? 1 : 0;
                face.wasSpeaking = true; motion.wake();
                interval = 85 + Math.random() * 95;
            } else {
                if (face.wasSpeaking) {
                    face.wasSpeaking = false; face.tTalkA = 0; face.tTalkB = 0;
                    if (Math.random() < 0.55) { face.tSmile = 1; smileOff.interval = 1400 + Math.random() * 1200; smileOff.start(); }
                }
                interval = 120;
            }
            start();
        }
    }
    Timer { id: smileOff; onTriggered: face.tSmile = 0 }
    Timer { // her frames: 30 a second while she listens or speaks, 15 awake and quiet; asleep and settled, none
        id: motion
        property double last: Date.now()
        property int still: 0
        function wake() { still = 0; face.rests = false; }
        interval: (face.st.speaking || face.st.hearing || face.talking() || face.sweep || Math.abs(face.mvVX) + Math.abs(face.mvVT) > 0.01) ? 33 : 66
        repeat: true
        running: face.visible && base.status === Image.Ready && !face.rests
        onRunningChanged: if (running) last = Date.now()
        onTriggered: {
            const now = Date.now(), dt = Math.min(250, now - last); last = now;
            const ease = (w, t, tau) => w + (t - w) * Math.min(1, dt / tau);
            face.wTalkA = ease(face.wTalkA, face.tTalkA, 70); face.wTalkB = ease(face.wTalkB, face.tTalkB, 70);
            face.wBlink = ease(face.wBlink, face.tBlink, 110); face.wSmile = ease(face.wSmile, face.tSmile, 400);
            const settled = Math.abs(face.tTalkA - face.wTalkA) + Math.abs(face.tTalkB - face.wTalkB)
                          + Math.abs(face.tBlink - face.wBlink) + Math.abs(face.tSmile - face.wSmile) < 0.02;
            // asleep she rests only with her head back in the middle
            if (face.asleep && settled && Math.abs(face.mvX) + Math.abs(face.mvT) < 0.01) { if (++still > 8) { face.rests = true; return; } } else still = 0;
            const s = now / 1000, slow = face.asleep, fast = !!face.st.speaking;
            const amp = slow ? 0.012 : fast ? 0.03 : 0.025, sp = slow ? 0.6 : fast ? 1.4 : 1;
            // toward the person who spoke (-1 left .. 1 right as one faces her), while they speak and 10 s after: the turn
            // leads and the lean follows it, settling a little past; she dips slightly as she goes (nina-card's lean)
            const x = face.sweep ? face.sweepAt(now - face.sweepFrom) : face.side * face.turnBy(face.floor, slow, now - face.floorAt);
            const there = x !== 0, calm = there ? 0.3 : 1;
            const k = Math.tanh(1.3 * x) / Math.tanh(1.3);
            for (let n = Math.ceil(dt / 8), h = dt / 1000 / n; n-- > 0;) {
                face.mvVX += (30 * (k - face.mvX) - 9 * face.mvVX) * h; face.mvX += face.mvVX * h;
                face.mvVT += (13 * (face.mvX * Math.pow(Math.abs(face.mvX), 0.4) - face.mvT) - 5 * face.mvVT) * h; face.mvT += face.mvVT * h;
            }
            face.phase = (face.phase + dt / 1000 * sp) % 3600;
            face.driftAmp += (amp * calm - face.driftAmp) * Math.min(1, dt / 500);
            face.leanX += ((face.lean && !there ? 0.02 : 0) - face.leanX) * Math.min(1, dt / 600);
            const p = face.phase, a = face.driftAmp;
            face.ox = 0.035 * face.mvX + a * 0.4 * Math.sin(p * 0.7) + face.leanX;
            face.oy += (a * 0.4 * Math.sin(p * 0.48 + 1) - 0.01 * Math.min(1, Math.abs(face.mvVX) / 2) - face.oy) * Math.min(1, dt / 120);
            face.tilt = 0.087 * face.mvT + 0.01 * (a / Math.max(amp, 0.001)) * calm * Math.sin(p * 0.55); // .087: five degrees
            face.zoom = 1.05 + 0.004 * Math.sin(s * 2 * Math.PI / 4.5);
        }
    }

    // Where the film is drawn: ONE RULE for every person and every area, by the area's proportion against the film's. The
    // film covers the area, its overflow cut, never stretched: at its own proportion it is whole, narrower its sides go,
    // wider its bottom (its head is at its top). It is cut no further than its head: past that the film is scaled to the
    // area with its head whole, in the middle, her ground beside it.
    Item {
        id: film
        readonly property real ratio: base.implicitHeight > 0 ? base.implicitWidth / base.implicitHeight : 0.8 // the film's own
        readonly property real ca: height > 0 ? width / height : 1
        // the part of the film that is seen, in its fractions
        readonly property size vis: ca > ratio ? Qt.size(1, ratio / ca) : Qt.size(ca / ratio, 1)
        readonly property point org: Qt.point((1 - vis.width) * (face.head.width < 1 ? face.head.x / (1 - face.head.width) : 0.5),
                                              (1 - vis.height) * (face.head.height < 1 ? face.head.y / (1 - face.head.height) : 0))
        anchors.horizontalCenter: parent.horizontalCenter
        y: face.border
        width: Math.min(parent.width - 2 * face.border, (parent.height - face.border) * ratio / face.head.height)
        height: Math.min(parent.height - face.border, (parent.width - 2 * face.border) / (ratio * face.head.width))
    }

    Item { // the frames: the shader's textures (an Image hidden gives none: they stay shown, under it), and themselves the
        // face where the shader is not
        id: rig
        anchors.fill: film
        opacity: face.fade // under the shader too: a texture is taken before it
        transform: gl.on ? [] : sway
        readonly property list<QtObject> sway: [
            Rotation { origin.x: rig.width / 2; origin.y: rig.height * 0.62; angle: face.ox * 28 },
            Translate { x: face.ox * rig.width * 0.12; y: face.oy * rig.height * 0.12 },
            Scale { origin.x: rig.width / 2; origin.y: rig.height * 0.62; xScale: face.zoom - 0.01; yScale: face.zoom - 0.01 }
        ]
        component Frame: Image {
            anchors.fill: parent
            fillMode: Image.PreserveAspectCrop
            verticalAlignment: Image.AlignTop
            asynchronous: true
            smooth: true
            property bool there: status === Image.Ready
        }
        Frame { id: base; objectName: "face"; source: face.frame("neutral")
                onStatusChanged: {
                    if (status === Image.Ready) face.shown();
                    if (status === Image.Error && face.standInFace === "" && Presenter.standIn.name) face.noFace = Presenter.standIn.name;
                } } // her panel has no face of it: her own look
        Frame { id: talkA; source: face.frame("talk-a"); opacity: face.wTalkA }
        Frame { id: talkB; source: face.frame("talk-b"); opacity: face.wTalkB }
        Frame { id: smile; source: face.frame("smile"); opacity: face.wSmile }
        Frame { id: blink; source: face.frame("blink"); opacity: face.wBlink }
        Frame { id: depth; source: face.frame("depth"); visible: false }
    }
    // her rings (rings.frag), drawn again only when her persona or her film's layout changes: at rest, not each frame
    ShaderEffect {
        id: rings
        anchors.fill: film
        anchors.margins: -face.border
        property var td: depth
        property real zoom: 1.05                          // her zoom at rest (her breathing moves face.zoom each frame)
        property vector2d vis: Qt.vector2d(film.vis.width, film.vis.height)
        property vector2d org: Qt.vector2d(film.org.x, film.org.y)
        property vector2d pad: Qt.vector2d(film.width > 0 ? face.border / film.width : 0, film.height > 0 ? face.border / film.height : 0)
        property vector2d texel: Qt.vector2d(1 / Math.max(1, depth.implicitWidth), 1 / Math.max(1, depth.implicitHeight))
        fragmentShader: "qrc:/qt/qml/Nina/shaders/rings.frag.qsb"
    }
    ShaderEffectSource {
        id: ringsMap
        objectName: "face-rings"
        sourceItem: rings
        hideSource: true
        visible: false
        smooth: true
    }
    ShaderEffect {
        id: gl
        objectName: "face-gl"
        anchors.fill: film
        anchors.margins: -face.border                 // the scheme: her glow and shadow reach into the border
        // Qt's software renderer (a machine without a GPU; the tests' offscreen) runs no shader: the frames themselves
        readonly property bool on: base.there && depth.there && status !== ShaderEffect.Error
                                   && GraphicsInfo.api !== GraphicsInfo.Software
        visible: on
        opacity: face.fade
        // a persona without an overlay yet: the base in its place, weight 0
        property var t0: base
        property var t1: talkA.there ? talkA : base
        property var t2: talkB.there ? talkB : base
        property var t3: blink.there ? blink : base
        property var t4: smile.there ? smile : base
        property var td: depth
        property var tm: ringsMap
        property real w1: talkA.there ? face.wTalkA : 0
        property real w2: talkB.there ? face.wTalkB : 0
        property real w3: blink.there ? face.wBlink : 0
        property real w4: smile.there ? face.wSmile : 0
        property real zoom: face.zoom
        // her head's turn (face.vert): the drift, larger than the web's pixel shift, since here her features move whole
        property vector2d turn: Qt.vector2d(face.ox * face.turnGain, face.oy * face.turnGain)
        property vector2d size: Qt.vector2d(width, height)
        property vector2d vis: Qt.vector2d(film.vis.width, film.vis.height)
        property vector2d org: Qt.vector2d(film.org.x, film.org.y)
        // the scheme (face.frag): none without one
        property real lit: face.scheme ? 1 : 0
        property vector2d pad: Qt.vector2d(film.width > 0 ? face.border / film.width : 0, film.height > 0 ? face.border / film.height : 0)
        property vector2d light: Qt.vector2d(-0.8 - face.ox * 1.5, -0.4 - face.oy * 1.5)   // against her head's turn
        property vector2d texel: Qt.vector2d(1 / Math.max(1, depth.implicitWidth), 1 / Math.max(1, depth.implicitHeight))
        property color bg: face.schemeGround
        Behavior on bg { ColorAnimation { duration: 600 } }
        property color rimColor: face.rimColor
        property color glowColor: face.glowColor
        property real rimIntensity: face.rimIntensity
        property real glowAmount: face.glowAmount
        property real shadowOpacity: face.shadowOpacity
        property real exposure: face.exposure
        property real bottomFade: 0.18
        property real tilt: face.tilt
        // once, her light as the shader gets it, in her log: a face drawn black shows why (31 Dec, the owner's VM)
        Timer {
            running: base.status === Image.Ready
            interval: 3000
            onTriggered: console.info("nina-face: light: scheme " + (face.scheme || "none") + ", lit " + gl.lit
                + ", exposure " + gl.exposure.toFixed(2) + ", rim " + gl.rimIntensity.toFixed(2) + ", glow " + gl.glowAmount.toFixed(2)
                + ", border " + face.border.toFixed(0))
        }
        mesh: GridMesh { resolution: Qt.size(48, 80) }
        vertexShader: "qrc:/qt/qml/Nina/shaders/face.vert.qsb"
        fragmentShader: "qrc:/qt/qml/Nina/shaders/face.frag.qsb"
        onStatusChanged: if (status === ShaderEffect.Error) console.warn("nina-qt: her face's shader:", log)
    }
    component Side: Rectangle { // an area too wide for the film: its sides go into her ground, no hard line
        visible: base.there && film.width < face.width && !face.scheme   // the scheme: the shader's border instead
        y: film.y; width: 32; height: film.height
        property bool last: false
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: last ? 1 : 0; color: Theme.ground }
            GradientStop { position: last ? 0 : 1; color: Qt.rgba(Theme.ground.r, Theme.ground.g, Theme.ground.b, 0) }
        }
    }
    Side { x: film.x }
    Side { x: film.x + film.width - width; last: true }
    Rectangle { // she sleeps, and her picture is as dark as her orb (the car's, on a desk too)
        objectName: "asleep-veil"
        anchors.fill: parent
        visible: face.asleep && base.there && !face.scheme   // the scheme: her own exposure instead (face.frag)
        color: Qt.rgba(20 / 255, 16 / 255, 14 / 255, 0.45)
    }
    Rectangle { // darker at the top (her bar) and at the bottom (nina-card.js .face::after)
        anchors.fill: parent
        visible: base.there && !face.day
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(20 / 255, 16 / 255, 14 / 255, 0.55) }
            GradientStop { position: 0.18; color: "transparent" }
            GradientStop { position: 1; color: "transparent" }
        }
    }
    Rectangle { // her lower part darker, her words read on it
        id: foot
        // by day in the car only her foot, a short soft shade under her white invitation (the owner, 31 Dec); on a desk
        // by day none (her lower part dissolves into the light ground, face.frag)
        // by day deeper where her words are: a white or pale shirt under them kept them faint (ivx-image, 31 Dec)
        objectName: "foot-shade"
        visible: !face.day || face.car
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        // by day it reaches up as her sentence has lines (guest-depot, 1 Jan: the first of three was on her cream ground)
        readonly property int lines: invitation.visible ? Math.max(1, invitation.lineCount) : 1
        height: parent.height * (face.day ? Math.min(0.55, 0.25 + 0.1 * (lines - 1)) : 0.55)
        readonly property real midAt: face.day ? (lines > 1 ? 0.2 : 0.4) : 0.5
        readonly property real midShade: face.day ? 0.3 : (face.car ? 0.3 : 0.46)
        readonly property real footShade: face.day ? 0.72 : (face.car ? 0.6 : 0.92) // the car by night: Live's .face::after
        function shadeAt(y) { // how dark it is at its own y
            const t = y / height;
            return t <= 0 ? 0 : t < midAt ? midShade * t / midAt : midShade + (footShade - midShade) * Math.min(1, (t - midAt) / (1 - midAt));
        }
        gradient: Gradient {
            GradientStop { position: 0; color: "transparent" }
            GradientStop { position: foot.midAt; color: Qt.rgba(20 / 255, 16 / 255, 14 / 255, foot.midShade) }
            GradientStop { position: 1; color: Qt.rgba(20 / 255, 16 / 255, 14 / 255, foot.footShade) }
        }
    }

    Rectangle { // the car: her picture flows from the System UI's ground beside her (Solarized dark or light) at its left
        // edge, where her window meets the System UI's screen (the owner, 28 December 2026: "a bit fading"), not a hard line
        id: edge
        objectName: "edge-fade"
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: 32
        visible: face.car && base.there && !face.scheme   // the scheme: her ground is the System UI's already
        property color ground: Presenter.screenMode === "day" ? Theme.carDay : Theme.carNight
        Behavior on ground { ColorAnimation { duration: 600 } } // as the System UI's own change (Theme.qml's fade)
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: edge.ground }
            GradientStop { position: 0.45; color: Qt.rgba(edge.ground.r, edge.ground.g, edge.ground.b, 0.45) }
            GradientStop { position: 1; color: Qt.rgba(edge.ground.r, edge.ground.g, edge.ground.b, 0) }
        }
    }

    ColumnLayout { // the car: Live's ha-card padding 14 16, the hint 18 above the bottom; from her top bar down, its gap 10 under it
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: parent.bottom; margins: face.car ? 16 * face.s : 12
                  topMargin: cardBox.visible ? face.underBar : Math.max(face.topInset, Math.min(face.underBar, face.height * 0.0825))
                  bottomMargin: face.car ? Math.max(14 * face.s, face.bottomInset) : 12 }
        spacing: 8
        Item { visible: cardBox.visible; Layout.fillHeight: true } // a card open over her: it and her chat in her lower part, as before
        // what her screen shows open: over her lower half
        Flickable {
            id: cardBox
            Layout.fillWidth: true
            Layout.rightMargin: face.glyphRoom // her glyphs
            Layout.leftMargin: face.carGlyphRoom
            Layout.preferredHeight: Math.min(shown.implicitHeight, face.height * 0.5)
            visible: !!shown.item && shown.implicitHeight > 0
            contentHeight: shown.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Loader {
                id: shown
                width: parent.width
                // the car: no card over her face, of hers or any other: the System UI draws it in its cards' area (IVX-HMI 20.7)
                sourceComponent: face.car ? null : face.stageOpen ? stageC : face.openGuest ? guestC : null
            }
        }
        Item { // her conversation's part: her face's whole height from under her top bar to her line (her bottom in the
            // car), as Live's .chat (flex 1) has it, its newest at the bottom (the owner, 28 December 2026: on Live "it's just
            // running from down up ... just fading when it's reached almost 90% up to the screen"; in place of 24 December's
            // part below her gradient's 55%). Kept when empty, so her line and her hint stay at her bottom. Her chat fills it
            // and slides its lines up within it as they come (its glide), a short conversation at its bottom (its margin).
            // A card open over her (the desktop's): less of it, under the card, as before
            // Its top: Live's gap under her top bar, less of a gap where the area is low, and never above her bar's lower edge:
            // her words go on up to almost 90% of the height, and none is seen behind her name and her buttons (the owner, 29
            // December 2026, in place of that morning's part under her lips). By the area and her bar, not by whose panel it is
            id: said
            Layout.fillWidth: true
            Layout.fillHeight: !cardBox.visible
            Layout.preferredHeight: cardBox.visible ? Math.min(chat.contentHeight, face.height * 0.16) : -1
            Layout.rightMargin: face.glyphRoom // her glyphs
            Layout.leftMargin: face.carGlyphRoom
            Chat { id: chat; anchors.fill: parent; visible: count > 0; clear: Math.max(0, face.underBar - said.parent.y - said.y); onTapped: face.tapped() }
        }
        Button { // a new profile: her setup (a Google account linked names it)
            id: setup
            objectName: "setup-open"
            visible: !face.car && Presenter.profile !== "" && Presenter.account === "" && !!Presenter.panel.web
            text: "Set her up"
            Layout.alignment: Qt.AlignHCenter
            focusPolicy: Qt.StrongFocus
            Keys.onReturnPressed: (e) => { if (!e.isAutoRepeat) { Presenter.askSetup(); } } // a held key is one press
            onClicked: Presenter.askSetup()
            leftPadding: 18; rightPadding: 18; topPadding: 9; bottomPadding: 9
            contentItem: Label { text: setup.text; color: "white"; font.weight: Font.Medium }
            background: Rectangle { radius: height / 2; color: setup.down ? Theme.press : Theme.accent; FocusRing { r: setup.height / 2 } }
        }
        Label { // another profile's window in front: it hears and speaks (the user: "one profile at a time from topmost window")
            objectName: "aside"
            visible: !face.car && !!Presenter.status.aside
            Layout.alignment: Qt.AlignHCenter
            text: "Another Nina window has the microphone"
            color: Theme.note
            font.pixelSize: Theme.small
        }
        Label { // the car: Live's .hint on her face: white, shadowed, centred, 18 above the bottom
            Layout.fillWidth: face.car || face.unreachable !== ""
            // the car: one line lower than its place, into her picture's shaded foot (the owner, 31 Dec); a sentence of
            // more lines keeps its place, clear of her credit (ivx-image, 31 Dec: a three-line one touched it)
            Layout.bottomMargin: !face.car ? 0 : lineCount > 1 ? 4 * face.s : -12 * face.s
            horizontalAlignment: face.car ? Text.AlignHCenter : Text.AlignLeft
            lineHeight: face.car ? 1.6 : 1
            font.pixelSize: face.car ? 16 * face.s : Theme.font
            // plain white by day as by night, raised on a dark shadow (the owner, 31 Dec)
            style: face.car ? Text.Raised : Text.Normal
            styleColor: Qt.rgba(0, 0, 0, 0.7)
            id: invitation
            objectName: "nothing-open"
            visible: !face.openGuest && !face.stageOpen && Presenter.said === "" && Presenter.heard === ""
            wrapMode: Text.WordWrap
            text: face.unreachable !== "" ? face.unreachable : face.car ? "Say “" + face.herName + "”, or tap the mic." : "Say “" + face.herName + "”, or write to " + (Presenter.standIn.said ? "them" : "her") + "."
            color: face.car ? "white" : Theme.empty
        }
        RowLayout {
            Layout.fillWidth: true
            visible: !face.car
            spacing: 8
            TextField {
                id: say
                objectName: "say"
                Layout.fillWidth: true
                placeholderText: "Write to " + face.herName
                placeholderTextColor: Qt.rgba(1, 1, 1, 0.45)
                color: Theme.text
                leftPadding: 14; rightPadding: 14
                background: Rectangle { radius: height / 2; color: Qt.rgba(0, 0, 0, 0.45); border.color: say.activeFocus ? Theme.focus : Theme.fieldBorder }
                onAccepted: face.send()
            }
            Loader { Component.onCompleted: setSource("EButton.qml", { d: { text: "Send", act: { path: "type" } }, ctx: face, inRow: true }) }
        }
    }

    // the glyphs on her right edge, under her top bar (after her words in Tab's order: the open card, her line, then these)
    Glyphs { visible: !face.car; active: !face.car; anchors { right: parent.right; rightMargin: 8; top: parent.top; topMargin: face.topInset + 8 } }
    // the car's on her left edge, the edge that faces the cards, from 22% of her height down (IVX-HMI 20.7)
    // Live's 22% down; at the car's scale her top row wraps, and the dock starts under it (not over her buttons)
    readonly property real dockTop: Math.max(height * 0.22, topInset + 8 * s)
    Glyphs { id: carGlyphs; car: true; visible: face.car; active: face.car; room: face.height - face.dockTop
             anchors { left: parent.left; top: parent.top; topMargin: face.dockTop } }

    Label { // Live's .credit: whose picture it is, at its bottom left
        objectName: "credit"
        visible: face.car && base.status === Image.Ready
        anchors { left: parent.left; leftMargin: 10; bottom: parent.bottom; bottomMargin: 6 }
        // a stand-in's own, as its package says it (its terms ask for it); as Live's where it says none
        text: !face.standInDir ? "Claudia by anabology · AI-generated" : Presenter.standIn.credit || face.herName + " · AI-generated"
        color: Qt.rgba(1, 1, 1, face.day ? 0.75 : 0.55)   // in her foot's shade, by day as by night
        font.pixelSize: 10 * face.s; font.letterSpacing: 0.2
    }
    Component { id: guestC; GuestCard { guest: face.openGuest } }
    Component { id: stageC; StageCard { stage: face.screen.stage } }

    // the acts of her face's own buttons, as a card's are (EButton: ctx.act), and their names
    function buttonName(text, what) { return "nina.button." + text; }
    function nameOf(name) { return "nina." + name; }
    function act(a) { if (a.path === "type") send(); }
    function send() {
        const t = say.text.trim();
        if (!t) return;
        Presenter.act("type", t, function (err) { if (!err) say.text = ""; });
    }
}
