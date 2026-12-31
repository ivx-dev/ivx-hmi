// Her car panel (CarPanel, 370x400, the owner's: the right column of a 1280x400 display, her own window): her picture
// over all of it with her bar on it (her name, mic, voice, small), the glyphs of docked cards on its left edge, no
// pages or typing; her face and
// conversation inside it, her reply growing as she says it; hidden (small), her stream and state run on; its controls
// in Tab order
import QtQuick
import QtTest
import Nina

TestCase {
    id: tc
    name: "Car"
    when: windowShown
    visible: true
    width: 320; height: 400

    Component { id: carC; CarPanel { width: 320; height: 400 } }
    Component { id: deskFaceC; FaceView { width: 320; height: 400 } }
    property var car: null

    function shown(name) { const x = findChild(car, name); return !!x && x.visible; }
    function inside(x) {
        const p = x.mapToItem(car, 0, 0);
        return p.x >= -0.5 && p.y >= -0.5 && p.x + x.width <= car.width + 0.5 && p.y + x.height <= car.height + 0.5;
    }

    function test_1_noBarTitleGlyphsOrTypingOfItsOwn() {
        car = createTemporaryObject(carC, tc);
        compare(car.implicitWidth, 320); compare(car.implicitHeight, 400);
        verify(!findChild(car, "top"), "not the desktop's top bar");
        verify(!shown("say"), "no typing: her voice the way in");
        verify(!shown("glyph-weather"), "no glyph for the card that is up");
        verify(!shown("guest-open"), "no card over her face: the System UI draws it");
        verify(!shown("setup-open")); verify(!shown("aside"));
        verify(shown("face"), "her face");
        const f = findChild(car, "face");
        // her picture over the whole of it but the scheme's border (the owner, 31 December 2026: "add the extra border")
        const b = findChild(car, "view-nina").border;
        verify(b > 0 && b <= 12, "a border, small: " + b);
        verify(f.width <= car.width - 2 * b && f.height <= car.height - b, "inside the border: " + f.width + "x" + f.height);
        verify(f.width === car.width - 2 * b || f.height === car.height - b, "and filling it one way: " + f.width + "x" + f.height);
        compare(f.fillMode, Image.PreserveAspectCrop); // covered: not stretched, not banded
    }
    // her bar on her picture, inside the panel: her microphone and voice switch her prefs as Live's card does; Home and
    // "–" are asked of the System UI (Presenter.askHost: ivx.persona/2) and shown only while a host takes them; they change
    // nothing of hers. CONTROL: no host, no Home and no "–".
    SignalSpy { id: asked; target: Presenter; signalName: "hostAsk" }
    function test_7_herBarOnHerPicture() {
        car = createTemporaryObject(carC, tc);
        asked.clear();
        tryVerify(() => Presenter.up);
        Presenter.hostAsks = false;
        verify(!shown("car-small"), "CONTROL: no host, no –");
        Presenter.hostAsks = true;
        waitForRendering(car); // her bar laid out anew with the button
        for (const n of ["car-bar", "car-name", "car-orb", "car-mic", "car-voice", "car-small"]) {
            verify(shown(n), n + " shown"); verify(inside(findChild(car, n)), n + " inside the panel");
        }
        // Home and Settings are the car's top bar's (the owner, 24 December 2026): not on her picture, with a host or without
        verify(!findChild(car, "car-home") && !findChild(car, "car-gear"), "no home and no gear on her picture");
        compare(findChild(car, "car-buttons").children.length, 3, "mic, voice and make small only");
        const xs = ["car-mic", "car-voice", "car-small"].map(n => findChild(car, n).mapToItem(car, 0, 0).x);
        verify(xs.every((x, i) => i === 0 || x > xs[i - 1]), "Live's order, then make small last: " + xs);
        compare(findChild(car, "car-bar").y, 0, "on her picture's top: no strip above it");
        // her eyes are at a quarter of her height: her row, wrapped at 320 for a long name as Live's narrow card does, ends above them, and
        // her picture is shown from its top
        verify(findChild(car, "car-bar").implicitHeight <= car.height * 0.25, "her row clear of her eyes: " + findChild(car, "car-bar").implicitHeight);
        const nm = findChild(car, "car-name");
        verify(nm.width >= nm.implicitWidth - 0.5 && nm.width > 0, "her name whole: " + nm.width + " of " + nm.implicitWidth);
        compare(findChild(car, "face-gl").org.y, 0, "her picture from its top");
        const mic = !!Presenter.prefs.mic, voice = !!Presenter.prefs.voice;
        const heard = () => { let n = 0; for (let i = 0; i < asked.count; ++i) n += asked.signalArguments[i][0] === "hear"; return n; };
        const face = findChild(car, "view-nina");
        mouseClick(face, face.width / 2, face.height * 0.4);
        compare(heard(), 1, "her face tapped: a hand turned to her");
        compare(!!Presenter.prefs.mic, mic, "and nothing of hers is switched by it");
        mouseClick(findChild(car, "car-mic"));
        tryCompare(Presenter.prefs, "mic", !mic);
        compare(heard(), mic ? 1 : 2, "her microphone switched on says so too; switched off does not");
        asked.clear();
        mouseClick(findChild(car, "car-voice"));
        tryCompare(Presenter.prefs, "voice", !voice);
        mouseClick(findChild(car, "car-small"));
        compare(asked.count, 1);
        compare(asked.signalArguments[0][0], "small");
        compare(!!Presenter.prefs.mic, !mic, "small changes nothing of hers");
        mouseClick(findChild(car, "car-mic")); mouseClick(findChild(car, "car-voice")); // as it was, for the next tests
        tryCompare(Presenter.prefs, "mic", mic);
        compare(heard(), mic ? 1 : 0, "neither her voice nor small is a turning to her");
        tryCompare(Presenter.prefs, "voice", voice);
        Presenter.hostAsks = false;
    }
    function test_2_herReplyGrowsInsideIt() {
        car = createTemporaryObject(carC, tc);
        fake.push({ turn: { text: "How long to the office?" } });
        fake.push({ said: { text: "Twenty-four minutes, " } });
        tryVerify(() => shown("chat"));
        fake.push({ said: { text: "with light traffic on the ring road." } });
        tryCompare(Presenter.conversation[Presenter.conversation.length - 1], "text",
                   "Twenty-four minutes, with light traffic on the ring road.");
        const chat = findChild(car, "chat");
        wait(100);
        verify(inside(chat), "the chat inside the panel");
        verify(chat.width <= 320, "by its width");
    }
    function test_3_hiddenItsStreamRunsOn() {
        car = createTemporaryObject(carC, tc);
        const n = Presenter.conversation.length;
        car.visible = false; // minimized
        fake.push({ turn: { text: "Are you there?" } });
        tryCompare(Presenter.conversation, "length", Math.min(20, n + 1));
        verify(Presenter.up, "her link up while hidden");
        car.visible = true;
        tryVerify(() => shown("chat"));
    }
    // a card that is up (here her own weather) is drawn in the System UI's cards' area, never over her face: her view
    // shows nothing of it, and Tab reaches her own controls (her glyphs, her bar) inside the panel. CONTROL: the record
    // has a card up.
    function test_4_noCardOverHerFaceAndTabReachesHerControls() {
        car = createTemporaryObject(carC, tc);
        tryCompare(Presenter.screen, "openGuest", "weather"); // CONTROL
        wait(200);
        verify(!shown("guest-open"), "no card over her face");
        verify(!shown("stage-card"), "nor the stage");
        car.forceActiveFocus();
        let reached = false;
        for (let i = 0; i < 12 && !reached; i++) {
            keyClick(Qt.Key_Tab);
            const f = car.Window.activeFocusItem;
            reached = !!f && f !== car && car.contentItem && isAncestor(car, f);
        }
        verify(reached, "Tab reaches a control of hers inside the panel");
    }
    // her core gone: after a moment the panel says so over her face; her panel back, it is gone at once
    function test_5_herCoreGoneIsSaid() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        verify(!shown("core-gone"), "her core there: nothing said");
        fake.drop();
        verify(!shown("core-gone"), "not at once: a stream reopened is not her core gone");
        tryVerify(() => shown("core-gone"), 3000, "her core gone said");
        fake.up();
        tryVerify(() => !shown("core-gone"), 1000, "back: gone");
    }
    // her conversation as her panel keeps it comes with her state: a view back after a break draws the turns it
    // missed, and none twice (nina-controller's case 6)
    function test_6_herTurnsWhileAwayAreDrawnOnReturn() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        fake.push({ turn: { text: "Is the boot open?" } });
        fake.push({ replyDone: { said: "No, it is closed." } });
        fake.drop();
        fake.setConversation([
            { turn: { text: "Is the boot open?" } }, { replyDone: { said: "No, it is closed." } },
            { turn: { text: "And the windows?" } }, { replyDone: { said: "All four are shut." } }]);
        fake.up();
        tryVerify(() => Presenter.conversation.length >= 4);
        const c = Presenter.conversation.slice(-4).map(l => l.who + ": " + l.text);
        compare(c, ["you: Is the boot open?", "nina: No, it is closed.", "you: And the windows?", "nina: All four are shut."]);
        compare(Presenter.conversation.filter(l => l.text === "Is the boot open?").length, 1, "none twice");
        fake.setConversation([]); // the next tests start from none
    }
    // the glyphs of her docked cards on her picture's left edge (IVX-HMI 20.7): one for each card that is not up, none for
    // the one that is, 60x68 with a word, from 22% of her height down, four at most; a tap brings its card up and the
    // one that was up gets a glyph. CONTROL: the card that is up has none.
    function test_8_glyphsOfDockedCardsOnHerLeftEdge() {
        car = createTemporaryObject(carC, tc);
        tryCompare(Presenter.screen, "openGuest", "weather");
        tryVerify(() => shown("glyph-music"));
        verify(!shown("glyph-weather"), "CONTROL: the card that is up has no glyph");
        // Live's .tab times the car's scale, flush on her left edge, from 22% down (under her top row where it wraps), as
        // many as fit in her height, newest on top (the stage, docked, first, as Live has it)
        waitForRendering(car); // the dock laid out
        const s = Theme.carScale, shownG = ["glyph-stage", "glyph-music", "glyph-timers"].filter(n => shown(n));
        verify(shownG.length >= 2, "at least two fit: " + shownG);
        compare(shownG[0], "glyph-stage"); compare(shownG[1], "glyph-music");
        for (const n of shownG) {
            const x = findChild(car, n);
            verify(inside(x), n + " inside the panel");
            compare(x.width, 60 * s); compare(x.height, 68 * s);
            const at = x.mapToItem(car, 0, 0);
            compare(at.x, 0, n + " flush on the left edge");
            verify(at.y >= car.height * 0.22 - 0.5, n + " from 22% down: " + at.y);
        }
        verify(findChild(car, "glyph-stage").mapToItem(car, 0, 0).y < findChild(car, "glyph-music").mapToItem(car, 0, 0).y, "newest on top");
        compare(findChild(car, "glyph-music").Accessible.name, "radio", "Live's word for the radio");
        mouseClick(findChild(car, "glyph-music"));
        tryCompare(Presenter.screen, "openGuest", "music");
        tryVerify(() => shown("glyph-weather"), 2000, "the card that was up is docked: its glyph");
        verify(!shown("glyph-music"), "the card up now has none");
        // her own tool's card (music) has no place in the cards' area yet (the build's part 8): a glyph only, and its tap
        // shows nothing she cannot show: no card over her face
        verify(!shown("guest-open"), "nothing over her face after the tap");
        wait(50); // the glyphs drawn anew with the record: the old ones gone first
        mouseClick(findChild(car, "glyph-weather")); // as it was
        tryCompare(Presenter.screen, "openGuest", "weather");
    }
    function isAncestor(a, b) { for (let x = b; x; x = x.parent) if (x === a) return true; return false; }
    // Who stands in for her: its face's frames from the folder her core names, and the name it is called by; she
    // herself again: her own look and name. CONTROL first: her own.
    function test_9_whoStandsInShowsItsFaceAndName() {
        car = createTemporaryObject(carC, tc);
        const own = String(findChild(car, "face").source);
        verify(own.indexOf("/personas/") > 0, "her own look: " + own);
        const dir = String(Presenter.assets).replace(/^file:\/\//, "").replace(/\/?$/, "/") + "personas/contact";
        fake.push({ personas: { personas: [{ name: "nina", said: "Nina" },
            { name: "elio", said: "Elio", standsIn: true, here: true, voice: "Enceladus", face: dir,
              credit: "Elio · invented · AI-generated" }] } });
        tryCompare(Presenter.standIn, "said", "Elio");
        tryVerify(() => String(findChild(car, "face").source) === "file://" + dir + "/neutral.webp", 2000, "its face from the folder her core names");
        tryCompare(findChild(car, "face"), "status", Image.Ready);
        compare(findChild(car, "nothing-open").text, "Say “Elio”, or tap the mic.");
        verify(shown("credit")); compare(findChild(car, "credit").text, "Elio · invented · AI-generated", "whose picture it is, as its package says it");
        fake.push({ personas: { personas: [{ name: "nina", said: "Nina", here: true }, // someone here who does not stand in: she
            { name: "elio", said: "Elio", standsIn: true, face: dir }] } });
        tryVerify(() => String(findChild(car, "face").source) === own, 2000, "her own look again");
        compare(findChild(car, "nothing-open").text, "Say “Nina”, or tap the mic.");
        verify(!Presenter.standIn.said, "nobody stands in");
    }

    // A narrower panel, a longer name: the name whole, the buttons under it where they do not fit beside it. CONTROL: her
    // own name on the car's panel, beside them.
    function test_9a_everyNameWholeAt320() {
        car = createTemporaryObject(carC, tc, { width: 320, height: 400 });
        Presenter.hostAsks = true;
        const bar = findChild(car, "car-bar"), name = findChild(car, "car-name"), buttons = findChild(car, "car-buttons");
        const called = (said) => {
            fake.push({ personas: { personas: [{ name: "nina", said: "Nina" },
                { name: "another", said: said, standsIn: true, here: true, voice: "Kore", face: "/none" }] } });
            tryCompare(name, "text", said);
            waitForRendering(car);
            verify(name.width >= name.implicitWidth - 0.5, "her name whole: " + name.width + " of " + name.implicitWidth);
            const right = name.mapToItem(car, name.width, 0).x, left = buttons.mapToItem(car, 0, 0).x;
            verify(bar.wraps ? buttons.y >= name.mapToItem(bar, 0, name.height).y : right < left, "nothing over it: " + right + ", " + left);
            verify(inside(buttons), "her buttons inside");
        };
        called("Ida");
        verify(!bar.wraps, "a short name: one row");
        called("Wilhelmina");
        verify(bar.wraps, "a long one: her buttons under it");
        verify(bar.implicitHeight <= car.height * 0.25, "clear of her eyes: " + bar.implicitHeight);
        car.width = 480;
        called("Wilhelmina");
        verify(!bar.wraps, "at a larger car's 480: one row");
        fake.push({ personas: { personas: [{ name: "nina", said: "Nina", here: true }] } });
        tryVerify(() => !Presenter.standIn.said);
        Presenter.hostAsks = false;
    }

    // Who stands in, its face her panel's (a desktop's core, Live's: no folder named): its frames asked of her panel's web,
    // /personas/NAME/face/, as Live's card asks; none there: her own look, and the name it is called by still. CONTROL:
    // a folder named is still the folder (test_9)
    function test_9b_whoStandsInWithItsFaceOnHerPanel() {
        const was = fake.stateNow();
        const st = JSON.parse(JSON.stringify(was));
        st.facts = st.facts || {};
        st.facts.panel = { web: "127.0.0.1:9", grpc: "unix:/x.sock" }; // nothing answers there: no face
        fake.setState(st); fake.drop(); fake.up();
        car = createTemporaryObject(carC, tc);
        const f = findChild(car, "face"), own = String(f.source), seen = [];
        f.sourceChanged.connect(() => seen.push(String(f.source)));
        fake.push({ personas: { personas: [{ name: "nina", said: "Nina" },
            { name: "elio", said: "Elio", standsIn: true, here: true, voice: "Enceladus" }] } });
        tryCompare(Presenter.standIn, "said", "Elio");
        tryVerify(() => seen.indexOf("http://127.0.0.1:9/personas/elio/face/neutral.webp") >= 0, 2000, "asked of her panel: " + seen);
        tryVerify(() => String(f.source) === own, 5000, "none there: her own look");
        compare(findChild(car, "nothing-open").text, "Say “Elio”, or tap the mic.");
        fake.push({ personas: { personas: [{ name: "nina", said: "Nina", here: true }, { name: "elio", said: "Elio", standsIn: true }] } });
        tryVerify(() => !Presenter.standIn.said, 2000, "nobody stands in");
        fake.setState(was); fake.drop(); fake.up();
    }

    // Her mood's look (panel.v1 Mood.artwork): in place of the day's while her panel tells one that the view has; changed
    // as Live changes it. Each test's own look is one that today is not.
    function lookUp() { const m = String(findChild(car, "face").source).match(/\/personas\/([^/]+)\/neutral.webp$/); return m ? m[1] : ""; }
    function otherThan(names) { return findChild(car, "view-nina").personas.find(x => names.indexOf(x) < 0); }
    function quick() {
        const v = findChild(car, "view-nina");
        v.fadeMs = 60; v.holdMs = 0;
        return v;
    }
    function told(st, look) { // her panel opened anew, with a look or none
        st = JSON.parse(JSON.stringify(st));
        st.facts = st.facts || {};
        if (look === undefined) delete st.facts.mood; else st.facts.mood = { artwork: look, mood: "quiet" };
        fake.setState(st); fake.drop(); fake.up();
        tryCompare(Presenter, "look", look || "");
    }
    function test_9c_herMoodsLook() {
        const was = fake.stateNow();
        car = createTemporaryObject(carC, tc);
        const v = quick(), day = v.lookOn(new Date()), one = otherThan([day]), two = otherThan([day, one]);
        compare(lookUp(), day, "CONTROL: none told, the day's");
        tryCompare(findChild(car, "face"), "status", Image.Ready);
        fake.push({ mood: { artwork: one, mood: "bright", override: "bright" } });
        verify(v.swapping, "her face goes out first"); compare(lookUp(), day);
        tryCompare(v, "persona", one); compare(lookUp(), one);
        tryVerify(() => !v.swapping && v.fade === 1, 2000, "and is there again");
        fake.push({ mood: { artwork: "no-such-look", mood: "odd" } });
        tryVerify(() => lookUp() === day && !v.swapping, 2000, "one that the view has not: the day's");
        fake.push({ mood: { artwork: two, mood: "calm" } });
        tryVerify(() => lookUp() === two && !v.swapping, 2000);
        fake.push({ mood: { mood: "calm" } });
        tryVerify(() => lookUp() === day && !v.swapping, 2000, "a mood without one: the day's");
        told(was, one); // the one she is in, for a view that opens now
        tryVerify(() => lookUp() === one && !v.swapping, 2000);
        told(was);
        tryVerify(() => lookUp() === day && !v.swapping, 2000, "a core without moods in its place: the day's");
    }
    function test_9d_twoMoodsInARowAreOneChange() {
        const was = fake.stateNow();
        car = createTemporaryObject(carC, tc);
        const v = quick(), day = v.lookOn(new Date()), one = otherThan([day]), two = otherThan([day, one]), seen = [];
        v.holdMs = 500;
        tryCompare(findChild(car, "face"), "status", Image.Ready);
        v.put(); // just now
        v.personaChanged.connect(() => seen.push(v.persona));
        fake.push({ status: { awake: true, speaking: true } }); // she speaks: it does not wait for that
        fake.push({ mood: { artwork: one } });
        wait(100);
        verify(!v.swapping && v.persona === day, "held: " + v.persona);
        fake.push({ mood: { artwork: two } });
        tryCompare(v, "persona", two, 2000);
        compare(seen, [two]);
        // another while the new one comes: that one next, and she is not left faded
        v.holdMs = 0;
        tryVerify(() => !v.swapping, 2000);
        fake.push({ mood: { artwork: one } });
        verify(v.swapping);
        wait(80);
        fake.push({ mood: { artwork: day } });
        tryVerify(() => v.persona === day && !v.swapping && v.fade === 1, 3000);
        // many of them do not keep her away: she is dressed anew while they come
        seen.length = 0;
        for (let i = 0; i < 8; ++i) { fake.push({ mood: { artwork: i % 2 ? one : two } }); wait(30); }
        verify(seen.length > 0, "still out");
        tryVerify(() => v.persona === one && !v.swapping, 3000);
        told(was);
        fake.push({ status: liveAsleep });
    }
    function test_9e_aStandInsFaceComesBeforeHerMoods() {
        const was = fake.stateNow();
        car = createTemporaryObject(carC, tc);
        const v = quick(), day = v.lookOn(new Date()), one = otherThan([day]);
        const dir = String(Presenter.assets).replace(/^file:\/\//, "").replace(/\/?$/, "/") + "personas/" + otherThan([day, one]);
        fake.push({ personas: { personas: [{ name: "elio", said: "Elio", standsIn: true, here: true, face: dir }] } });
        const f = findChild(car, "face");
        tryVerify(() => String(f.source) === "file://" + dir + "/neutral.webp", 2000);
        tryCompare(f, "status", Image.Ready);
        // he puts on something else: the same one, another folder of frames
        const other = String(Presenter.assets).replace(/^file:\/\//, "").replace(/\/?$/, "/") + "personas/" + one;
        fake.push({ personas: { personas: [{ name: "elio", said: "Elio", standsIn: true, here: true, face: other }] } });
        tryVerify(() => String(f.source) === "file://" + other + "/neutral.webp", 2000, "his other attire");
        tryCompare(f, "status", Image.Ready);
        fake.push({ personas: { personas: [{ name: "elio", said: "Elio", standsIn: true, here: true, face: dir }] } });
        tryVerify(() => String(f.source) === "file://" + dir + "/neutral.webp", 2000, "and the first again");
        tryCompare(f, "status", Image.Ready);
        fake.push({ mood: { artwork: one } });
        verify(!v.swapping, "nothing goes out under it");
        compare(String(f.source), "file://" + dir + "/neutral.webp"); compare(v.fade, 1);
        fake.push({ personas: { personas: [{ name: "nina", said: "Nina", here: true }] } });
        tryVerify(() => lookUp() === one, 2000, "she again: in her mood's");
        told(was);
    }
    // Her first face waits for her panel, and not for ever
    Component { id: faceC; FaceView { width: 320; height: 400; car: true; told: false } }
    function test_9f_herFirstFaceWaitsForHerPanel() {
        let v = createTemporaryObject(faceC, tc, { firstMs: 60000 });
        wait(150);
        compare(String(findChild(v, "face").source), "", "her orb, no face");
        v.told = true;
        verify(v.persona === v.wanted && !v.swapping, "at once then");
        v = createTemporaryObject(faceC, tc, { firstMs: 100 });
        compare(v.persona, "");
        tryVerify(() => v.persona === v.wanted, 2000, "a panel that says nothing: the day's");
    }
    Component { id: anyFaceC; FaceView { width: 320; height: 400; told: false } }
    function test_9g_inTheCarHerFirstFaceDoesNotWait() {
        let v = createTemporaryObject(anyFaceC, tc, { car: true });
        compare(v.persona, v.lookOn(new Date()), "the day's, before her panel has said anything");
        verify(!v.swapping && v.fade === 1, "there, not coming");
        v = createTemporaryObject(anyFaceC, tc);
        wait(150);
        compare(v.persona, "", "CONTROL: on a desk it waits");
    }

    // ---- Nina Live's own scenarios, run against the car (ivx-controller, 24 December: the first stage is a port, and
    // Live's scenarios catch what the port got wrong). Each is nina-testing's, its steps and judgements as there; the
    // name says which. tests/status.spec.mjs:
    readonly property var liveAsleep: ({ awake: false, mind: false, hearing: false, replying: false, speaking: false, ears: "local" })
    function liveStatus(s) { fake.push({ status: s }); }
    function asleepWith(more) { return Object.assign({}, liveAsleep, more); }
    // "her status line follows her state"
    function test_10_live_statusLineFollowsHerState() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        const line = findChild(car, "car-state");
        const cases = [
            ["asleep", asleepWith({})],
            ["asleep", asleepWith({ ears: "cloud" })],
            ["asleep", asleepWith({ hearing: true })], // a voice asleep is only a voice: not "listening"
            ["here", asleepWith({ awake: true, mind: true })],
            ["listening", asleepWith({ awake: true, mind: true, hearing: true })],
            ["thinking", asleepWith({ awake: true, mind: true, replying: true })],
            ["speaking", asleepWith({ awake: true, mind: true, speaking: true })],
            ["speaking", asleepWith({ mind: true, speaking: true })], // a note of hers, told asleep
        ];
        for (const [text, s] of cases) {
            // another state first, seen: a case with the line's text already shown would pass before its status arrived
            liveStatus(asleepWith({ awake: true, mind: true, replying: true })); tryCompare(line, "text", "thinking");
            liveStatus(s);
            tryCompare(line, "text", text, 5000, JSON.stringify(s));
        }
    }
    // "her orb: grey asleep, lit awake"
    function test_11_live_orbGreyAsleepLitAwake() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        const orb = findChild(car, "car-orb");
        liveStatus(liveAsleep);
        tryCompare(orb, "asleep", true);
        liveStatus({ awake: true, mind: true, speaking: true });
        tryCompare(orb, "asleep", false);
        tryCompare(orb, "speaking", true);
    }
    // Asleep she is a still picture, dimmed: no timer runs and not one frame is drawn, though her mind's link is open to hear
    // her name, and though the room is heard. CONTROL: awake she moves. Back within a moment.
    SignalSpy { id: swaps; signalName: "frameSwapped" }
    // dimmed: the veil over her, or in the screen's scheme (the car) her picture's own exposure lowered (face.frag)
    function dimmed(view) {
        const veil = findChild(view, "asleep-veil"), gl = findChild(view, "face-gl");
        return veil.visible || (gl.lit > 0.5 && gl.exposure < view.awakeExposure * 0.9);
    }
    function test_11b_asleepNothingMoves() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        const view = findChild(car, "view-nina"), veil = findChild(car, "asleep-veil");
        const here = asleepWith({ awake: true, mind: true });
        liveStatus(here);
        tryVerify(() => view.moves && !dimmed(view) && findChild(car, "face").status === Image.Ready, 5000, "CONTROL: awake");
        swaps.target = tc.Window.window;
        swaps.clear(); wait(500); verify(swaps.count > 2, "CONTROL: awake, frames are drawn: " + swaps.count);
        liveStatus(asleepWith({ mind: true }));
        tryVerify(() => view.rests && !view.moves, 4000, "she rests");
        verify(dimmed(view), "dimmed asleep"); verify(!veil.visible, "the car: her exposure, not the veil"); compare(view.tBlink, 1);
        wait(600); swaps.clear(); // the orb's ring is still
        liveStatus(asleepWith({ mind: true, hearing: true })); wait(300);
        liveStatus(asleepWith({ mind: true })); wait(1500);
        verify(!view.moves); verify(swaps.count <= 1, "nothing is drawn: " + swaps.count);
        const at = Date.now();
        liveStatus(here);
        tryVerify(() => view.moves && !dimmed(view) && view.wBlink < 0.5, 1000, "awake within a moment");
        liveStatus(asleepWith({ mind: true, speaking: true })); // a note told asleep: her mouth moves
        wait(300); verify(view.moves && !dimmed(view));
        liveStatus(liveAsleep);
        tryVerify(() => !view.moves, 4000);
        swaps.target = null;
    }
    // On a desk as in the car (the user, 27 December 2026): asleep with her mind's link open she rests, dimmed, and no
    // frame is drawn. CONTROL: awake she moves.
    function test_11c_onADeskAsleepNothingMovesEither() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        const here = asleepWith({ awake: true, mind: true });
        liveStatus(here);
        const view = createTemporaryObject(anyFaceC, tc, { car: false, firstMs: 100 });
        const veil = findChild(view, "asleep-veil");
        tryVerify(() => view.moves && !veil.visible, 5000, "CONTROL: awake on a desk, she moves");
        liveStatus(asleepWith({ mind: true }));
        tryVerify(() => view.rests && !view.moves, 4000, "on a desk asleep, her mind's link open: she rests");
        verify(veil.visible, "dimmed as in the car");
        liveStatus(here);
        tryVerify(() => view.moves && !veil.visible, 1000, "awake within a moment");
    }
    // "asleep through Google: one word and a cloud, on the phone's screen too" (the car's screen here)
    function test_12_live_asleepThroughGoogleOneWordAndACloud() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        const line = findChild(car, "car-state");
        liveStatus(asleepWith({ ears: "cloud" }));
        tryVerify(() => shown("car-cloud"), 5000, "the status arrived: its cloud drawn");
        compare(line.text, "asleep");
        compare(line.Accessible.description, "listening for her name through Google");
        compare(line.lineCount, 1, "one line");
        verify(inside(findChild(car, "car-cloud")), "its cloud inside the panel");
        liveStatus(asleepWith({ ears: "local" }));
        tryVerify(() => !shown("car-cloud"));
        compare(line.text, "asleep");
        compare(line.Accessible.description, "");
    }

    // the bubbles drawn now in her chat, by whose: a page opened anew in Live; here her Presenter outlives a panel, so the
    // judgement is on the last lines drawn
    function bubbles(who) {
        const chat = findChild(car, "chat"), out = [];
        for (let k = 0; k < chat.count; k++) { const it = chat.itemAtIndex(k); if (it && it.mine === (who === "you")) out.push(it.text); }
        return out;
    }
    // The owner met "Say Nina" in a guest whose image had no key, her microphone and voice shown on, and asked what
    // was broken (24 December 2026). While her mind cannot be reached (her status's unreachable: her words for it) her
    // panel says them in place of its invitation, her line says she cannot answer, and her microphone and voice show
    // off and take no tap, whatever the preferences are. CONTROL before and after: the invitation, the switches as
    // the preferences say; and her words are not shown once her session is open, even if a status still carried them.
    function test_12_withNoKeyHerPanelSaysSoAndInvitesNobody() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        fake.push({ prefs: { mic: true, voice: true } });
        fake.push({ status: { awake: false, mind: false, unreachable: "" } });
        const mic = findChild(car, "car-mic"), voice = findChild(car, "car-voice"), hint = findChild(car, "nothing-open"),
              line = findChild(car, "car-state");
        const was = clearRecord(); // a card left open by a test before would be in the invitation's place
        tryVerify(() => hint.visible, 5000, "CONTROL: her invitation is not shown with nothing open");
        tryCompare(mic, "on", true); tryCompare(voice, "on", true);
        compare(line.text, "asleep");
        const invitation = hint.text;
        verify(/^Say “.+”, or tap the mic\.$/.test(invitation), "CONTROL, her invitation: " + invitation);
        // WHITE ON A WHITE SHIRT (ivx-image, 31 December 2026: her invitation faint over a pale shirt by day): by day the
        // shade behind her invitation's middle is at least half dark; by night as before. CONTROL: 31 December's, 0.44 there.
        const foot = findChild(car, "foot-shade"), mode = Presenter.screenMode;
        tryVerify(() => hint.mapToItem(car, 0, 0).y > car.height / 2, 3000, "her invitation at her foot: " + hint.mapToItem(car, 0, 0).y);
        for (const m of ["day", "night"]) {
            Presenter.screenMode = m;
            tryVerify(() => foot.visible, 2000, m + ": her foot's shade");
            const dark = foot.shadeAt(hint.mapToItem(foot, 0, hint.height / 2).y);
            if (dark < (m === "day" ? 0.5 : 0.4)) Presenter.screenMode = mode;
            verify(dark >= (m === "day" ? 0.5 : 0.4), m + ": the shade behind her invitation's middle is " + dark.toFixed(2));
        }
        Presenter.screenMode = mode;
        const words = "I have no key yet, so I can't hear or answer you. It is placed when the car is set up.";
        fake.push({ status: { unreachable: words } });
        tryCompare(hint, "text", words);
        verify(hint.visible, "her words are not shown");
        tryVerify(() => hint.width <= car.width && hint.lineCount > 1, 3000, "her words do not fit her panel: " + hint.width + " of " + car.width + ", lines " + hint.lineCount);
        verify(hint.mapToItem(car, 0, 0).y >= 0 && hint.mapToItem(car, 0, hint.height).y <= car.height, "her words leave her panel: " + hint.mapToItem(car, 0, 0).y + " + " + hint.height + " of " + car.height);
        compare(line.text, "can't answer yet");
        const credit = findChild(car, "credit");
        const clear = () => hint.mapToItem(car, 0, hint.height).y - (hint.lineHeight - 1) * hint.font.pixelSize - credit.mapToItem(car, 0, 0).y;
        tryVerify(() => clear() <= 0, 2000, "her sentence of " + hint.lineCount + " lines clear of her credit: " + clear() + " px over it");
        // by day the shade reaches its first line too (guest-depot, 1 January 2027: it was on her cream ground). CONTROL: a
        // shade of one line's height, 0 there
        Presenter.screenMode = "day";
        tryVerify(() => foot.visible, 2000, "day: her foot's shade");
        const first = hint.mapToItem(foot, 0, hint.height / hint.lineCount / 2).y, top = foot.shadeAt(first);
        Presenter.screenMode = mode;
        verify(top >= 0.3, "day: the shade behind the first of her sentence's " + hint.lineCount + " lines is " + top.toFixed(2));
        // why (revisor, 31 December 2026): no internet says so; a key missing, nothing said and a word not known: as before
        fake.push({ status: { unreachable: "I can't reach the internet right now, so I can't answer you.", unreachable_why: "network" } });
        tryCompare(line, "text", "no internet");
        fake.push({ status: { unreachable: words, unreachable_why: "key" } });
        tryCompare(line, "text", "can't answer yet");
        fake.push({ status: { unreachable: words, unreachable_why: "elsewhere" } });
        tryCompare(line, "text", "can't answer yet");
        fake.push({ status: { unreachable: words, unreachable_why: "" } });
        compare(mic.on, false); compare(voice.on, false);
        fake.clearCalls();
        mouseClick(mic); mouseClick(voice);
        wait(200);
        verify(!fake.calls().some(c => c.call === "SetPrefs"), "a tap changed a preference nobody can see: " + JSON.stringify(fake.calls()));
        verify(Presenter.prefs.mic && Presenter.prefs.voice, "her preferences changed");
        fake.push({ status: { mind: true } }); // her session open, the words still in this status: not shown
        tryCompare(hint, "text", invitation);
        tryCompare(mic, "on", true); tryCompare(voice, "on", true);
        verify(line.text !== "can't answer yet", "her line still says she cannot answer: " + line.text);
        fake.push({ status: { mind: false, unreachable: "I can't reach the internet right now, so I can't answer you.", unreachable_why: "network" } });
        tryCompare(line, "text", "no internet");
        fake.push({ status: { mind: true, unreachable: "", unreachable_why: "" } }); // reached again: over by itself
        tryVerify(() => line.text !== "no internet", 2000, "reached again, her line still says no internet");
        fake.push({ status: { mind: false, unreachable: "" } }); // asleep, her session closed, nothing failed
        tryCompare(line, "text", "asleep");
        compare(hint.text, invitation);
        putBack(was);
    }
    // tests/topbar.spec.mjs: "mic and voice switch her preferences"
    function test_13_live_micAndVoiceSwitchHerPreferences() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        fake.push({ prefs: { mic: false, voice: true } });
        const mic = findChild(car, "car-mic"), voice = findChild(car, "car-voice");
        tryCompare(mic, "on", false); tryCompare(voice, "on", true);
        fake.clearCalls();
        mouseClick(mic);
        tryVerify(() => fake.calls().some(c => c.call === "SetPrefs" && c.mic === true), 5000, "{mic: true} asked");
        tryCompare(mic, "on", true);
        mouseClick(voice);
        tryVerify(() => fake.calls().some(c => c.call === "SetPrefs" && c.voice === false), 5000, "{voice: false} asked");
        tryCompare(voice, "on", false);
    }
    // tests/chat.spec.mjs: "a spoken turn and her reply" (its first step, the person's words as they are heard, cannot be
    // sent: her panel's protocol has no interim)
    function test_14_live_aSpokenTurnAndHerReply() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        fake.push({ status: { awake: true, mind: true, hearing: true } });
        fake.push({ turn: { text: "what time is it" } });
        fake.push({ status: { hearing: false, replying: true } });
        fake.push({ said: { text: "It's nine " } });
        fake.push({ said: { text: "in the morning." } });
        fake.push({ replyDone: { said: "It's nine in the morning." } });
        tryVerify(() => bubbles("nina").slice(-1)[0] === "It's nine in the morning.", 5000, "her reply: " + bubbles("nina").slice(-2));
        compare(bubbles("you").slice(-1)[0], "what time is it");
        const lines = Presenter.conversation.map(l => l.text);
        compare(lines.filter(x => x === "what time is it").length, 1, "the turn once");
        compare(lines.filter(x => x.indexOf("It's nine") === 0).length, 1, "her reply once, whole: " + lines.slice(-3));
    }
    // tests/chat.spec.mjs: "her explanation joins the conversation"
    function test_15_live_herExplanationJoinsTheConversation() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        fake.push({ explanation: { text: "The night scene turned the light off." } });
        tryVerify(() => bubbles("nina").slice(-1)[0] === "The night scene turned the light off.");
    }
    // tests/shell.spec.mjs: "her conversation so far is shown on a screen starting now"
    function test_16_live_herConversationSoFarOnAScreenStartingNow() {
        const at = Math.floor(Date.now() / 1000) - 60; // a minute ago
        fake.drop();
        fake.setConversation([{ at: at, turn: { text: "what is the weather tomorrow" } },
                              { at: at + 2, replyDone: { said: "Cloudy, eight degrees." } }]);
        fake.up();
        car = createTemporaryObject(carC, tc);
        tryVerify(() => bubbles("nina").indexOf("Cloudy, eight degrees.") >= 0, 5000, "her reply drawn: " + bubbles("nina"));
        verify(bubbles("you").indexOf("what is the weather tomorrow") >= 0);
        fake.setConversation([]);
    }
    // tests/shell.spec.mjs: "her screen loads" (its part a car has: her card, its state "asleep"; no side page, no
    // address looked for: a car's view has no shell)
    function test_17_live_herScreenLoads() {
        fake.push({ status: liveAsleep });
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        tryCompare(findChild(car, "car-state"), "text", "asleep");
        verify(shown("face"));
    }

    // tests/screens-shared.spec.mjs: "a tool's card is her core's: none without it; put by her core, …" (the car's part:
    // her view makes no card of a tool's event by itself; her core's put is what docks; in the car the card that is up is
    // the System UI's to draw, so "open" is the record's, and its glyph is none)
    // the fixtures' record, cleared for a case and put back after it (the next cases read it)
    function clearRecord() {
        const was = fake.screen();
        fake.write({ drop: (was.guests || []).map(g => g.key), openGuest: "" });
        return was;
    }
    function putBack(was) { fake.write({ guests: was.guests, openGuest: was.openGuest || "" }); fake.drop(); fake.up(); }
    function test_18_live_aToolsCardIsHerCores() {
        const was = clearRecord();
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        fake.push({ tool: { name: "web_search", args: { query: "news" }, result: { status: "done", text: "Three things happened today." } } });
        wait(800);
        verify(!shown("glyph-info"), "a screen made a tool's card by itself");
        compare((Presenter.screen.guests || []).length, 0);
        fake.write({ put: [{ key: "music", kind: "music", scene: "music", title: "Music", station: "Test FM", at: String(Date.now()) }], openGuest: "music" });
        tryCompare(Presenter.screen, "openGuest", "music");
        verify(!shown("glyph-music"), "the card that is up has no glyph");
        fake.write({ put: [{ key: "info", kind: "info", scene: "info", title: "Info", text: "News.", at: String(Date.now()) }], openGuest: "info" });
        tryVerify(() => shown("glyph-music") && Presenter.screen.openGuest === "info", 5000, "both cards: the radio docked, the info up");
        verify(!shown("glyph-info"));
        compare(Presenter.screen.guests.map(g => g.key).sort(), ["info", "music"]);
        putBack(was);
    }
    // tests/screens-shared.spec.mjs: "a screen starting later shows what the others show"
    function test_19_live_aScreenStartingLaterShowsWhatTheOthersShow() {
        const was = clearRecord();
        fake.write({ put: [{ key: "music", kind: "music", scene: "music", title: "Music", station: "Test FM", at: String(Date.now()) },
                           { key: "info", kind: "info", scene: "info", title: "Info", text: "News.", at: String(Date.now()) }], openGuest: "info" });
        fake.drop(); fake.up();
        car = createTemporaryObject(carC, tc);
        tryVerify(() => shown("glyph-music"), 5000, "the radio docked, as the record has it");
        compare(Presenter.screen.openGuest, "info");
        verify(!shown("glyph-info"));
        putBack(was);
    }

    // her turns from just under her bar down to her bottom, as Live's own screen has them (the owner, 28 December 2026:
    // "it's just running from down up ... The dialog is just fading when it's reached almost 90% up to the screen"; in
    // place of 24 December's, below 55% of her height): the newest at the bottom, the older fading out over the top 35%
    // of it, no hard cut; at Live's sizes
    // a tall panel: her chat from just under her bar; a low one (the car's 320×400), where her bar is more of the height: from
    // her bar's lower edge, about 86% of it (the owner, 29 December 2026: "it completely disappears on the half of the Nina
    // screen. In the PC version, the dialog scrolled up until probably 90%"). How it fades: tst_chat
    function test_20_herTurnsFromUnderHerBarDown_data() {
        return [{ tag: "low, 320x400", w: 320, h: 400, low: true }, { tag: "tall, 480x720", w: 480, h: 720, low: false }];
    }
    function test_20_herTurnsFromUnderHerBarDown(d) {
        car = createTemporaryObject(carC, tc, { width: d.w, height: d.h });
        tryVerify(() => Presenter.up);
        for (let k = 0; k < 10; k++) {
            fake.push({ turn: { text: "Question number " + k + " about the road ahead and the weather there?" } });
            fake.push({ replyDone: { said: "Answer " + k + ": dry, eight degrees, light traffic on the ring road." } });
        }
        const chat = findChild(car, "chat"), bar = findChild(car, "car-bar");
        tryVerify(() => chat.count >= 12 && !chat.gliding && chat.atYEnd, 3000, "settled at the newest");
        wait(200);
        const top = chat.mapToItem(car, 0, 0).y, under = bar.mapToItem(car, 0, bar.implicitHeight).y;
        verify(top >= under - 0.5 && top <= under + 16 * Theme.carScale, "her turns from: " + top + ", " + under);
        verify(inside(chat));
        verify(chat.mapToItem(car, 0, chat.height).y >= car.height - 40 * Theme.carScale, "down to her bottom: " + chat.mapToItem(car, 0, chat.height).y);
        const b = chat.itemAtIndex(chat.count - 1);
        compare(findChild(b, "text").font.pixelSize, 16, "Live's size");
        verify(Math.abs(b.y + b.height - chat.contentY - chat.height) <= 1, "the newest at the bottom");
        compare(b.opacity, 1, "the newest not faded");
        verify(chat.fade > chat.height * 0.18 && chat.fade <= chat.height * 0.35 + 0.01, "faded over Live's top 35%, or less of a low area: " + chat.fade / chat.height);
        let high = null; // a line drawn at the top of her chat: faded out, not cut
        for (let k = 0; k < chat.count; k++) { const it = chat.itemAtIndex(k); if (it && it.y + it.height > chat.contentY && it.y < chat.contentY + chat.gap + 0.5) { high = it; break; } }
        verify(high, "a line at the top of her chat");
        // the shader's, at the middle of the first row; the software renderer's, the whole line's by its last rows (Chat)
        if (chat.masks) verify(chat.seen(13) < 0.5, "faded at the top: " + chat.seen(13));
        else verify(high.opacity < 0.7, "faded at the top: " + high.opacity);
    }
    // Live's .flag: hidden without surprises; "⚑ N" for the new ones; a quiet "⚑" for those only open; a tap asks her
    function test_21_herFlagAsLives() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        verify(!shown("car-flag"), "CONTROL: no surprises, no flag");
        const st = JSON.parse(JSON.stringify(fake.stateNow()));
        st.facts = st.facts || {}; st.facts.surprises = { unseen: 2, open: 3 };
        fake.setState(st); fake.drop(); fake.up();
        tryVerify(() => shown("car-flag"));
        const f = findChild(car, "car-flag");
        compare(f.contentItem.text, "⚑ 2");
        verify(inside(f));
        fake.clearCalls();
        waitForRendering(car); // her name's row laid out with the flag
        mouseClick(f);
        tryVerify(() => fake.calls().some(c => c.call === "Do" && c.action === "type" && c.arg === "What surprised you?"), 5000,
                  "asked: " + JSON.stringify(fake.calls()));
        st.facts.surprises = { unseen: 0, open: 3 };
        fake.setState(st); fake.drop(); fake.up();
        tryCompare(f.contentItem, "text", "⚑");
        delete st.facts.surprises;
        fake.setState(st); fake.drop(); fake.up();
        tryVerify(() => !shown("car-flag"));
    }

    // her look of the day turns at LOCAL midnight, as Live's (nina-card.js: names[(day * 7 + year) % 8], its day by the
    // local date): five minutes before and after the 24th of December 2026 began, here
    function test_22_herLookOfTheDayByTheLocalDate() {
        car = createTemporaryObject(carC, tc);
        const v = findChild(car, "view-nina");
        compare(v.lookOn(new Date(2026, 11, 23, 23, 55)), "sketch", "the 23rd, day 357");
        compare(v.lookOn(new Date(2026, 11, 24, 0, 5)), "snapshot", "the 24th, day 358, from local midnight");
        compare(v.lookOn(new Date(2026, 0, 1, 0, 1)), v.personas[(1 * 7 + 2026) % 8], "the first day of a year is day 1");
    }

    // ---- the person's words as Live draws them (nina-kiosk nina-presenter.js, nina-card.js bubble()): her port's
    // hearing events (panel.proto 13-26), each by the hearing's number (seq)
    function yours() { return Presenter.conversation.filter(l => l.who === "you"); }
    function lastYours() { return yours().slice(-1)[0] || {}; }
    function fresh() { // a conversation of its own: what an earlier test left open is not this one's
        fake.drop(); fake.setConversation([]); fake.up();
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up && Presenter.conversation.length === 0 && Presenter.listeningTo === -1, 5000, "a fresh conversation");
    }
    function lastLabel() { // the newest bubble of the person's, as drawn
        const chat = findChild(car, "chat");
        for (let k = chat.count - 1; k >= 0; k--) { const it = chat.itemAtIndex(k); if (it && it.mine) return findChild(it, "text"); }
        return null;
    }
    function test_23_thePersonsWordsAsTheyAreHeard() {
        fresh();
        fake.push({ status: { awake: true, mind: true, hearing: true } });
        fake.push({ vadStart: { seq: 41 } });
        tryVerify(() => Presenter.listeningTo === 41, 3000, "a hearing open: " + Presenter.listeningTo);
        verify(!findChild(car, "listening"), "no dots before any word (the user, 2026-12-27): her orb says it");
        fake.push({ interim: { seq: 41, text: "play some" } });
        tryVerify(() => lastYours().text === "play some", 3000, "the words forming: " + JSON.stringify(lastYours()));
        verify(lastYours().live && !lastYours().parts[0].final && Presenter.listeningTo === -1);
        tryVerify(() => lastLabel() && lastLabel().text.indexOf("<i>") >= 0, 3000, "still forming: slanted and fainter");
        fake.push({ heard: { seq: 41, text: "play some jazz" } });
        tryVerify(() => lastYours().parts[0].final && lastYours().text === "play some jazz");
        fake.push({ vadStart: { seq: 42 } });
        fake.push({ interim: { seq: 42, text: "please" } });
        tryVerify(() => lastYours().text === "play some jazz please", 3000, "two utterances, one bubble: " + JSON.stringify(lastYours()));
        compare(lastYours().parts.length, 2);
        tryVerify(() => lastLabel().text.indexOf("\u2502") >= 0, 3000, "a cut between the two");
        fake.push({ turn: { text: "play some jazz please" } });
        tryVerify(() => !lastYours().live, 3000, "the turn closes it");
        compare(yours().filter(l => l.text === "play some jazz please").length, 1, "once, not again for the turn");
        // her own voice heard back: its bubble goes
        fake.push({ vadStart: { seq: 43 } });
        fake.push({ interim: { seq: 43, text: "It's nine" } });
        tryVerify(() => lastYours().text === "It's nine");
        fake.push({ echo: { seq: 43, text: "It's nine" } });
        tryVerify(() => lastYours().text === "play some jazz please", 3000, "the echo's bubble gone: " + JSON.stringify(lastYours()));
        // the hearing stays open 2.5 s after the voice ends, for the words to come (her orb pulses meanwhile)
        fake.push({ vadStart: { seq: 44 } });
        tryVerify(() => Presenter.listeningTo === 44);
        fake.push({ vadEnd: { seq: 44 } });
        wait(1000);
        compare(Presenter.listeningTo, 44, "still listening a second after its end");
        tryVerify(() => Presenter.listeningTo === -1, 4000);
        // asleep: a voice is only a voice (her orb does not pulse: tst_orb)
        fake.push({ status: { awake: false, mind: true } });
        fake.push({ vadStart: { seq: 45 } });
        tryVerify(() => Presenter.listeningTo === 45);
        fake.push({ phantomName: { seq: 45 } });
        tryVerify(() => Presenter.listeningTo === -1);
    }
    function test_24_aVoiceOverHersHerNameAloneAndAnAside() {
        fresh();
        fake.push({ status: { awake: true, mind: true, speaking: true } });
        const before = yours().length;
        // over her voice: held until a barge-in decides
        fake.push({ vadStart: { seq: 51, tentative: true } });
        fake.push({ interim: { seq: 51, text: "stop" } });
        wait(300);
        compare(yours().length, before, "CONTROL: a tentative hearing is not drawn");
        fake.push({ bargeIn: { seq: 51, heard: "stop" } });
        tryVerify(() => lastYours().text === "stop" && lastYours().parts[0].final);
        fake.push({ turn: { text: "stop" } });
        tryVerify(() => !lastYours().live);
        // her name alone: its late transcript corrects the same bubble, not a second one (Live, 2026-12-01)
        fake.push({ bareName: { seq: 52 } });
        fake.push({ turn: { text: "Nina" } });
        tryVerify(() => lastYours().text === "Nina");
        fake.push({ heard: { seq: 52, text: "Hey Nina" } });
        tryVerify(() => lastYours().text === "Hey Nina", 3000, "corrected: " + JSON.stringify(yours().slice(-2)));
        compare(yours().filter(l => l.text === "Nina" || l.text === "Hey Nina").length, 1, "one bubble for her name");
        // a noise written as her name in quotes: no words
        const n = yours().length;
        fake.push({ interim: { seq: 53, text: "'Nina'" } });
        wait(300);
        compare(yours().length, n, "'Nina' in quotes is a noise");
        // words not for her: the open bubble greys and closes
        fake.push({ interim: { seq: 54, text: "not for you" } });
        tryVerify(() => lastYours().text === "not for you");
        fake.push({ aside: { text: "not for you" } });
        tryVerify(() => lastYours().aside === true && !lastYours().live);
        const chat = findChild(car, "chat");
        tryVerify(() => { for (let k = chat.count - 1; k >= 0; k--) { const it = chat.itemAtIndex(k); if (it && it.mine) return it.own === 0.55; } return false; });
    }
    function test_25_aTypedLineOnceAndHerFlagFromItsEvent() {
        fresh();
        fake.push({ typed: { text: "set a timer for tea" } });
        fake.push({ turn: { text: "set a timer for tea" } });
        tryVerify(() => lastYours().text === "set a timer for tea");
        wait(200);
        compare(yours().filter(l => l.text === "set a timer for tea").length, 1, "typed, then its turn: once");
        verify(!shown("car-flag"), "CONTROL: no surprises");
        fake.push({ surprises: { unseen: 4, open: 4 } });
        tryVerify(() => shown("car-flag"));
        compare(findChild(car, "car-flag").contentItem.text, "\u2691 4");
        fake.push({ surprises: { open: 4 } });
        tryCompare(findChild(car, "car-flag").contentItem, "text", "\u2691");
        fake.push({ surprises: {} });
        tryVerify(() => !shown("car-flag"));
    }
    // A note is her core's line to her model, never drawn on her panel, her voice on or off (in a guest a person read
    // 'A timer or an alarm the person set has rung: "tea". Tell them now, in a few words.' in italics when the tea
    // rang: 24 December 2026). CONTROL: what she then says of it is drawn, as any reply of hers.
    function test_26_aNoteToHerModelIsNeverDrawn() {
        fresh();
        const drawn = () => Presenter.conversation.map(l => l.who + ": " + l.text);
        const instruction = 'A timer or an alarm the person set has rung: "tea". Tell them now, in a few words.';
        for (const voice of [true, false]) {
            fake.push({ prefs: { voice: voice } });
            fake.push({ turn: { note: true, text: "NOTE (urgent): " + instruction } });
            fake.push({ said: { text: "Your tea is ready." } });
            fake.push({ replyDone: { said: "Your tea is ready." } });
            tryVerify(() => drawn().slice(-1)[0] === "nina: Your tea is ready.", 5000, "CONTROL, her own words of it, voice " + voice + ": " + drawn().slice(-2));
            verify(!drawn().some(l => l.indexOf("has rung") >= 0 || l.indexOf("Tell them") >= 0 || l.indexOf("note: ") === 0),
                   "her voice " + (voice ? "on" : "off") + ": the line to her model is drawn: " + JSON.stringify(drawn()));
        }
        fake.push({ prefs: { voice: true } });
    }

    // ---- her question as a card (s-6cc9d47a steps/question-card.md; Live's nina-choice.js): her event "card", the six
    // numbered events of a confirm, a press as choice_answer
    function q(state, more) { // a confirm card's view as core.CardView has it
        return Object.assign({ card: "confirm-r-7", generation: "g1", kind: "confirm", question: "Play SomaFM Groove Salad?",
            options: [{ id: "yes", label: "Yes, this once" }, { id: "no", label: "No" }, { id: "always", label: "Always for this" }],
            to: ["owner"], opened: 1000, until: 1120, state: state }, more || {});
    }
    function cards() { return Presenter.conversation.filter(l => l.who === "card"); }
    function settle() { // her chat placed, no slide running; a tap lands then
        const chat = findChild(car, "chat");
        tryVerify(() => !chat.gliding && !chat.settling, 1000, "her chat settled");
    }
    function drawn(id) { // the card as drawn in her chat, or null
        const chat = findChild(car, "chat");
        for (let k = 0; k < chat.count; k++) { const it = chat.itemAtIndex(k); const c = it && findChild(it, "card:" + id); if (c && c.visible) return c; }
        return null;
    }
    function labels(c) {
        const out = [];
        for (const id of ["yes", "no", "always", "a", "b", "c", "d", "e", "f"]) { const o = findChild(c, "opt:" + id); if (o && o.visible) out.push(findChild(o, "label").text); }
        return out;
    }
    function test_27_herQuestionAsACardThroughItsSixEvents() {
        fresh();
        fake.push({ turn: { text: "I am bored" } });
        fake.push({ card: q("open") });                                          // 1: she asks
        tryVerify(() => drawn("confirm-r-7"), 3000, "event 1: the card drawn");
        let c = drawn("confirm-r-7");
        compare(findChild(c, "question").text, "Play SomaFM Groove Salad?");
        compare(labels(c), ["Yes, this once", "No", "Always for this"], "the options in the card's order, in its words");
        verify(findChild(c, "opt:yes").height >= 48, "a 48 px target");
        verify(!findChild(c, "state").visible, "open: no state line");
        fake.clearCalls();
        mouseClick(findChild(c, "opt:yes"));
        tryVerify(() => fake.calls().some(x => x.call === "Do" && x.action === "choice_answer"), 3000, "a press is choice_answer");
        const d = fake.calls().find(x => x.action === "choice_answer");
        compare(JSON.parse(d.arg), { card: "confirm-r-7", generation: "g1", option: "yes" });
        fake.push({ turn: { text: "and something after it" } });
        fake.push({ card: q("withdrawn") });                                     // 4: the car drives off
        tryVerify(() => !drawn("confirm-r-7"), 3000, "event 4: off her screen");
        compare(cards().length, 0, "not drawn as closed either");
        fake.push({ card: q("open") });                                          // 5: the car stands again
        tryVerify(() => drawn("confirm-r-7"), 3000, "event 5: back");
        const conv = Presenter.conversation, at = conv.findIndex(l => l.who === "card");
        compare(conv[at + 1].text, "and something after it", "back where it was asked, not as a new question at the end");
        compare(cards().length, 1, "the same card, once");
        fake.push({ card: q("answered", { chosen: "yes", by: "tapped" }) });     // 2: answered
        tryVerify(() => drawn("confirm-r-7") && findChild(drawn("confirm-r-7"), "state").visible, 3000);
        c = drawn("confirm-r-7");
        compare(findChild(c, "state").text, "Chosen: Yes, this once (tapped)");
        verify(!findChild(c, "opt:no").enabled, "closed: no more presses");
        compare(findChild(findChild(c, "opt:yes"), "mark").text, "\u2713 Chosen");
        fake.push({ card: q("lapsed", { card: "confirm-r-8" }) });                // 3: nobody answered
        tryVerify(() => drawn("confirm-r-8"));
        compare(findChild(drawn("confirm-r-8"), "state").text, "No longer asked: nobody answered");
        fake.push({ card: q("replaced", { card: "confirm-r-9" }) });              // 6: a newer asking
        tryVerify(() => drawn("confirm-r-9"));
        compare(findChild(drawn("confirm-r-9"), "state").text, "Replaced by a newer question");
        fake.push({ card: q("withdrawn", { card: "confirm-r-10" }) });            // withdrawn before it was ever drawn
        wait(150);
        verify(!drawn("confirm-r-10") && cards().length === 3, "nothing drawn for it");
    }
    // a press she does not take: refused with its words, the card as it was; her conversation again (a reconnect) has
    // the cards with their states; past four options "Show N more"; a card of several ticks, then its Done
    SignalSpy { id: refusals; target: Presenter; signalName: "refused" }
    function test_28_aRefusedPressTheConversationAgainMoreAndSeveral() {
        fresh();
        fake.push({ card: q("open") });
        tryVerify(() => drawn("confirm-r-7"));
        settle(); // her chat's whole part from under her bar: its first line placed at its bottom a moment after it is made
        refusals.clear();
        fake.refuse = "another generation of this card";
        mouseClick(findChild(drawn("confirm-r-7"), "opt:no"));
        tryVerify(() => refusals.count === 1, 3000, "refused");
        verify(String(refusals.signalArguments[0][0]).indexOf("another generation of this card") >= 0);
        tryVerify(() => cards()[0].busy === "", 3000, "the press no longer pending");
        compare(cards()[0].card.state, "open", "the card as it was");
        fake.refuse = "";
        fake.drop();
        fake.setConversation([{ turn: { text: "I am bored" } }, { card: q("open") }, { card: q("answered", { chosen: "no", by: "said" }) },
                              { replyDone: { said: "All right, no music." } }]);
        fake.up();
        tryVerify(() => cards().length === 1 && cards()[0].card.state === "answered", 3000, "kept with her conversation, its last state");
        tryVerify(() => drawn("confirm-r-7"));
        compare(findChild(drawn("confirm-r-7"), "state").text, "Chosen: No (said)");
        const many = { card: "which-3", generation: "1", kind: "which", question: "Which station?", state: "open", none: "None of these",
            options: ["a", "b", "c", "d", "e", "f"].map(x => ({ id: x, label: "Station " + x.toUpperCase(), detail: x === "a" ? "ambient, from San Francisco" : "" })) };
        fake.push({ card: many });
        tryVerify(() => drawn("which-3"));
        let w = drawn("which-3");
        compare(labels(w), ["Station A", "Station B", "Station C", "Station D"], "four, then more");
        compare(findChild(w, "more").visible, true); compare(findChild(findChild(w, "more"), "label").text, "Show 2 more");
        compare(findChild(findChild(w, "opt:a"), "detail").text, "ambient, from San Francisco");
        verify(findChild(w, "opt:none").visible, "the option that closes it with none");
        fake.clearCalls();
        const chat = findChild(car, "chat"), more = findChild(w, "more"); // a tall card scrolls in her chat's part, as any line
        chat.follow = false;
        chat.contentY += more.mapToItem(chat, 0, 0).y - 4;
        waitForRendering(chat);
        verify(more.mapToItem(car, 0, 0).y >= 0 && more.mapToItem(car, 0, more.height).y <= car.height, "scrolled to it");
        mouseClick(more);
        tryVerify(() => labels(drawn("which-3")).length === 6, 3000, "all six");
        compare(fake.calls().length, 0, "more asks her nothing");
        chat.follow = true; chat.positionViewAtEnd(); // back to the newest, as a new line does
        const several = { card: "ways-4", generation: "2", kind: "ways", question: "Which rooms?", state: "open", multiple: true, done: "Go",
            options: [{ id: "a", label: "Kitchen" }, { id: "b", label: "Hall", ticked: true }] };
        fake.push({ card: several });
        tryVerify(() => drawn("ways-4"));
        w = drawn("ways-4");
        tryVerify(() => !chat.gliding, 1000, "her chat settled at the new card"); // a tap lands then
        verify(findChild(w, "opt:done").enabled, "something ticked: its Go");
        compare(findChild(findChild(w, "opt:done"), "label").text, "Go");
        mouseClick(findChild(w, "opt:a"));
        tryVerify(() => fake.calls().some(x => x.action === "choice_tick"), 3000);
        compare(JSON.parse(fake.calls().find(x => x.action === "choice_tick").arg), { card: "ways-4", generation: "2", option: "a", on: true });
        fake.push({ card: Object.assign({}, several, { state: "answered", chosen: "done", chosen_set: ["a", "b"], by: "tapped" }) });
        tryVerify(() => drawn("ways-4") && findChild(drawn("ways-4"), "state").visible, 3000, "answered: " + JSON.stringify(cards().map(l => l.card.card + " " + l.card.state)));
        compare(findChild(drawn("ways-4"), "state").text, "Chosen: Kitchen, Hall (tapped)");
    }
    // an open card is kept past her conversation's last 20; a closed one goes with the rest
    function test_29_anOpenCardIsKeptHoweverOld() {
        fresh();
        fake.push({ card: q("open") });
        fake.push({ card: q("answered", { card: "confirm-r-1", chosen: "no", by: "said" }) });
        for (let k = 0; k < 25; k++) fake.push({ replyDone: { said: "line " + k } });
        tryVerify(() => Presenter.conversation.some(l => l.text === "line 24"));
        verify(cards().some(l => l.card.card === "confirm-r-7"), "the open one still asked");
        verify(!cards().some(l => l.card.card === "confirm-r-1"), "CONTROL: the closed one let go");
        compare(Presenter.conversation.length, 20);
        // withdrawn, then answered in words: no event of it comes again, and it leaves nothing behind
        fake.push({ card: q("open", { card: "confirm-r-2" }) });
        fake.push({ card: q("withdrawn", { card: "confirm-r-2" }) });
        for (let k = 0; k < 25; k++) fake.push({ replyDone: { said: "later " + k } });
        tryVerify(() => Presenter.conversation.some(l => l.text === "later 24"));
        compare(Presenter.conversation.length, 20, "twenty shown: the withdrawn card not kept among them unseen");
        fake.push({ card: q("open", { card: "confirm-r-2" }) }); // were it told again after all: a new line, the newest
        tryVerify(() => Presenter.conversation.slice(-1)[0].who === "card");
    }
    function after(id) { // from the top of the card as drawn in her chat to its newest line's bottom
        const chat = findChild(car, "chat");
        let it = drawn(id); while (it && it.parent !== chat.contentItem) it = it.parent;
        return it ? chat.originY + chat.contentHeight - it.y : 0;
    }
    // a confirm card with its three options and her words after it, more than her chat's part holds: the card's top is
    // shown, so the question is read first; an open card is not faded; answered, the newest line is at the bottom again
    function test_30_anOpenCardShowsItsQuestionFirst() {
        fresh();
        fake.push({ turn: { text: "I am bored on this drive." } });
        fake.push({ replyDone: { said: "I can play some music. Shall I put on SomaFM Groove Salad?" } });
        fake.push({ card: q("open") });
        fake.push({ replyDone: { said: "Or a station of your own, a podcast you follow, or the news of the hour read out to you." } });
        fake.push({ replyDone: { said: "Tell me which, or tap one of them." } });
        tryVerify(() => drawn("confirm-r-7") && Presenter.conversation.length === 5);
        const chat = findChild(car, "chat");
        tryVerify(() => after("confirm-r-7") > chat.height, 1000, "it and her words after it more than her chat's part: " + after("confirm-r-7") + " > " + chat.height);
        const qn = () => findChild(drawn("confirm-r-7"), "question");
        wait(500); // settled: every placing of her chat done
        const qy = qn().mapToItem(chat, 0, 0).y;
        verify(qy >= 0 && qy + qn().height <= chat.height, "the question inside her chat's part: " + qy);
        verify(findChild(drawn("confirm-r-7"), "opt:yes").mapToItem(chat, 0, 0).y < chat.height, "its first option begun under it");
        // her lines after it push it up into the fade: open, it is not faded
        fake.push({ said: { text: "Or something else." } });
        fake.push({ replyDone: { said: "Or something else." } });
        wait(500);
        let it = drawn("confirm-r-7"); while (it && it.parent !== chat.contentItem) it = it.parent;
        verify(it && it.y - chat.contentY < chat.fade, "it is in the fade: " + (it ? it.y - chat.contentY : "not drawn"));
        compare(it.opacity, 1, "an open card is not faded");
        fake.push({ card: q("answered", { chosen: "yes", by: "tapped" }) });
        fake.push({ replyDone: { said: "Groove Salad is starting." } });
        tryVerify(() => chat.atYEnd, 3000, "answered: the newest at the bottom again");
    }
    // her real core with the real radio (s-6cc9d47a): the card comes, then her reply ("All right.") after it; the open
    // card is not the newest line, and its question is still what the person sees first
    // (her chat's part now her face's height from under her bar: her words after the card more than it holds)
    function test_32_herReplyAfterAnOpenCardLeavesItsQuestionShown() {
        fresh();
        fake.push({ card: q("open") });
        fake.push({ replyDone: { said: "All right." } });
        fake.push({ replyDone: { said: "The radio is ready, the volume where you left it." } });
        tryVerify(() => drawn("confirm-r-7") && Presenter.conversation.length === 3);
        const chat = findChild(car, "chat");
        tryVerify(() => after("confirm-r-7") > chat.height, 1000, "more than her chat's part: " + after("confirm-r-7") + " > " + chat.height);
        const qn = () => findChild(drawn("confirm-r-7"), "question");
        const inside = (what) => { wait(500); const y = qn().mapToItem(chat, 0, 0).y;
                                   verify(y >= 0 && y + qn().height <= chat.height, what + ": the question inside her chat's part: " + y); };
        inside("her reply after it");
        verify(!chat.atYEnd, "her reply under it, scrolled to");
        // the person scrolls down to her reply: left there; a new line: the question again
        chat.positionViewAtEnd(); chat.movementEnded();
        verify(!chat.follow, "scrolled down by the person");
        wait(300);
        verify(chat.atYEnd, "not taken back by itself");
        fake.push({ replyDone: { said: "Shall I?" } });
        inside("a new line");
        // answered: nothing is asked; the newest at the bottom, and how it was answered is seen (it fades by that line)
        fake.push({ card: q("answered", { chosen: "yes", by: "tapped" }) });
        tryVerify(() => chat.atYEnd, 3000, "answered: the newest at the bottom again");
        wait(300);
        const st = findChild(drawn("confirm-r-7"), "state");
        verify(st.visible && st.mapToItem(chat, 0, 0).y + st.height <= chat.height, "its state inside her chat's part");
        let it = drawn("confirm-r-7"); while (it && it.parent !== chat.contentItem) it = it.parent;
        verify(it.y - chat.contentY < 0, "its top above her chat's part: " + (it.y - chat.contentY));
        // answered with one line of hers after it, as she does: how it was answered is seen
        fresh();
        fake.push({ card: q("open") });
        tryVerify(() => drawn("confirm-r-7"));
        const c2 = findChild(car, "chat");
        fake.push({ card: q("answered", { chosen: "yes", by: "tapped" }) });
        fake.push({ replyDone: { said: "All right." } });
        tryVerify(() => c2.count === 2 && c2.atYEnd && !c2.gliding, 3000);
        wait(300);
        it = drawn("confirm-r-7"); while (it && it.parent !== c2.contentItem) it = it.parent;
        verify(it.opacity > 0.5, "and it is seen: " + it.opacity);
    }
    // a long answer of hers (the news, read out): taller than her chat's part twice over, it is the newest line and
    // is seen, not faded out by its top far above (the rehearsal on the image, 2026-12-24: neither it nor the question
    // before it was on her panel while she read it)
    function test_33_aLongAnswerIsSeen() {
        fresh();
        fake.push({ turn: { text: "what's the news today" } });
        let said = "Here are three headlines.";
        for (let k = 0; k < 9; k++) said += " From The Guardian, a long headline about the day's events, number " + k + ", read out.";
        fake.push({ replyDone: { said: said } });
        tryVerify(() => Presenter.conversation.some(l => l.text === said));
        const chat = findChild(car, "chat");
        wait(500); // settled
        const it = chat.itemAtIndex(chat.count - 1);
        verify(it && it.height > 2 * chat.height, "taller than twice her chat's part: " + (it ? it.height : "not drawn") + " > 2 x " + chat.height);
        verify(chat.atYEnd, "the newest at the bottom");
        verify(it.opacity > 0.9, "the newest line seen: " + it.opacity);
    }
    // her chat slides to the newest line, it does not jump (the user, 27 December: on the Pi "just jumping"): the
    // view passes through the places between, and ends at the newest; a person's finger stops the slide; a place
    // far away is jumped to (there the line seen before is no longer drawn: nothing to slide from; Chat's bound of
    // three parts is not reached by it). CONTROLS: no slide (the old jump), a slide a finger does not stop.
    // Her words as she speaks them, faster than a slide lasts (#13, the owner on the VM, 28 December: the chat "jumping in the
    // car image"): the newest line's bottom, seen every 16 ms, moves up in small steps only, never drifts more than a new
    // line below her chat's part, and is at its bottom soon after her last word. CONTROL: a slide stopped and begun again
    // from the new place at each word (887ecb0) jumped up to 103 px in 16 ms and left the line 150 px below the part.
    // at the car's scale, as her face is drawn, and at Live's own (the owner, 28 December: does the chat jump for a scale
    // its lengths do not follow?): what it measures moves it, so at either the slide is the same, its limits times s
    function test_35_herWordsAsSheSpeaksThemSlideAndDoNotJump_data() { return [{ tag: "car's scale", s: Theme.carScale }, { tag: "desktop's", s: 1 }]; }
    function test_35_herWordsAsSheSpeaksThemSlideAndDoNotJump(d) {
        // The bounds hold when the test gets its frames (late: more than 32 ms after the one before). A machine that gives them late (a busy CI) is tried again, three
        // times in all, and then skipped with its count; but only when a still scene of the same chat is late too: smooth
        // when still and late when it slides is the slide's own fault, and fails. CONTROL: a slow binding in the slide fails.
        const starved = (n, of) => n > 0.1 * of;
        let tries = [];
        for (let t = 0; t < 3; t++) {
            const r = herWordsSlide(d);
            tries.push(r);
            if (starved(r.lateSliding, r.sliding))
                verify(starved(r.lateStill, r.still), "smooth when still (" + r.lateStill + " of " + r.still + " late) and late when it slides ("
                       + r.lateSliding + " of " + r.sliding + "): the slide itself is slow");
            const holds = r.up <= 20 * d.s && r.below <= 60 * d.s && r.settled && Math.abs(r.bottom - r.height) <= 1;
            if (holds || !starved(r.lateSliding, r.sliding)) {
                verify(r.up <= 20 * d.s, "the newest line moves up in steps of at most 20 px times s in 16 ms, not jumps: " + r.up);
                verify(r.below <= 60 * d.s, "never more than a new line below her chat's part: " + r.below);
                verify(r.settled, "settled soon after her last word");
                verify(Math.abs(r.bottom - r.height) <= 1, "at the bottom of her chat's part: " + r.bottom + " of " + r.height);
                return;
            }
        }
        skip("this machine gave its frames late, still and sliding alike, three times: " + tries.map(r => r.lateStill + "/" + r.still
             + " still, " + r.lateSliding + "/" + r.sliding + " sliding").join("; "));
    }
    function herWordsSlide(d) {
        fresh();
        const chat = findChild(car, "chat");
        chat.s = d.s;
        try {
            for (let k = 0; k < 4; k++) fake.push({ replyDone: { said: "Line " + k + " of hers, long enough to take a line or two of her chat." } });
            tryVerify(() => chat.count >= 4 && !chat.gliding && chat.atYEnd, 3000, "settled at the newest");
            const frames = (n, each) => { let lateOnes = 0, then = Date.now(); for (let f = 0; f < n; f++) { wait(16); const at = Date.now(); if (at - then > 32) lateOnes++; then = at; each && each(); } return lateOnes; };
            const r = { still: 60, sliding: 0, lateSliding: 0 };
            r.lateStill = frames(r.still);          // the same chat, nothing moving
            fake.push({ heard: { seq: 90, heard: "tell me the news" } });
            wait(100);
            const words = ("Here are the headlines for today. From a paper of the town, a long headline about the day's events and what"
                           + " it means for the town, read out slowly, one word after another as she speaks it.").split(" ");
            const bottom = () => { const it = chat.itemAtIndex(chat.count - 1); return it ? it.y + it.height - chat.contentY : NaN; };
            let last = bottom();
            r.up = 0, r.below = 0;
            for (const w of words) {
                fake.push({ said: { text: w + " " } });
                r.sliding += 6;
                r.lateSliding += frames(6, () => {
                    const now = bottom();
                    if (!isNaN(now) && !isNaN(last)) r.up = Math.max(r.up, last - now);
                    if (!isNaN(now)) r.below = Math.max(r.below, now - chat.height);
                    last = now;
                });
            }
            r.settled = tryVerifyNoFail(() => !chat.gliding, 400);
            r.bottom = bottom(), r.height = chat.height;
            return r;
        } finally {
            chat.s = 1;
        }
    }
    function tryVerifyNoFail(condition, ms) { const until = Date.now() + ms; while (!condition() && Date.now() < until) wait(10); return condition(); }

    // her chat as Live's own screen draws it (nina-card.js on shell.html; the owner, 28 December 2026: "her dialog doesn't
    // have frame at all, it's just running from down up, and my responses have blue background"), in the car and on a
    // desk alike (one source): her words with no background behind them, on the left; the person's on the right in Live's
    // blue at 62%; her chat's part from just under her top bar (Live's gap 10 under her top row), a short conversation at
    // its bottom. CONTROL: origin/main drew hers in a grey box (rgba(60,60,60,.66) in the car), its part in her lower half
    function test_36_herWordsOnHerFaceHisInLivesBlueFromUnderHerBar_data() {
        const bar = () => findChild(car, "car-bar").implicitHeight; // from her bar's lower edge to Live's gap under it, by the area's height
        return [{ tag: "car", c: carC, w: 320, h: 400, s: Theme.carScale, from: bar },
                { tag: "a taller car's", c: carC, w: 480, h: 720, s: Theme.carScale, from: bar },
                { tag: "desk", c: deskFaceC, w: 450, h: 800, s: 1, from: () => car.topInset },
                { tag: "a low desk", c: deskFaceC, w: 320, h: 400, s: 1, from: () => car.topInset }]; // by the area, not by whose
    }
    function test_36_herWordsOnHerFaceHisInLivesBlueFromUnderHerBar(d) {
        const was = clearRecord(); // no card open over her (on a desk her chat is less under one)
        try { herWordsOnHerFace(d); } finally { putBack(was); }
    }
    function herWordsOnHerFace(d) {
        fresh(); // its car panel, and on a desk her face alone in its place
        if (d.c !== carC) { car.visible = false; car = createTemporaryObject(d.c, tc); }
        car.width = d.w; car.height = d.h;
        fake.push({ turn: { text: "Is the bakery on the corner open?" } });
        fake.push({ replyDone: { said: "It opens at seven and closes at noon today." } });
        const chat = findChild(car, "chat");
        tryVerify(() => chat.visible && chat.count >= 2, 3000, "her chat drawn");
        settle();
        let hers = null, his = null;
        tryVerify(() => {
            hers = his = null;
            for (let k = 0; k < chat.count; k++) {
                const it = chat.itemAtIndex(k);
                if (it && it.objectName.startsWith("nina:")) hers = it;
                if (it && it.mine) his = it;
            }
            return hers && his;
        }, 3000, "her line and his drawn");
        const herBubble = findChild(hers, "text").parent, hisBubble = findChild(his, "text").parent;
        compare(herBubble.color.a, 0, "no background behind her words: " + herBubble.color);
        verify(Qt.colorEqual(hisBubble.color, Qt.rgba(59 / 255, 110 / 255, 165 / 255, 0.62)), "his in Live's blue: " + hisBubble.color);
        compare(herBubble.mapToItem(chat, 0, 0).x, 0, "hers on the left");
        verify(Math.abs(hisBubble.mapToItem(chat, hisBubble.width, 0).x - chat.width) <= 0.5, "his on the right");
        // her words lie on her picture: a dark halo, as in the plugins' pages; his have their bubble
        const halo = findChild(hers, "text"), plain = findChild(his, "text");
        compare(halo.style, Text.Outline); compare(String(halo.styleColor), "#d9000000", "black at .85");
        verify(findChild(hers, "shadow").visible && !findChild(his, "shadow").visible, "a shadow under hers, none under his");
        compare(plain.style, Text.Normal);
        compare(hisBubble.radius, 20, "Live's corners"); compare(findChild(hers, "text").font.pixelSize, 16, "Live's size");
        const top = chat.mapToItem(car, 0, 0).y, under = d.from();
        verify(top >= under - 0.5 && top <= under + 10 * d.s + 0.5, "her chat's part from: " + top + ", " + under);
        verify(chat.height > car.height * 0.7, "its height: " + chat.height + " of " + car.height);
        const last = chat.itemAtIndex(chat.count - 1); // its slide over: the newest whole at the bottom
        tryVerify(() => !chat.gliding && Math.abs(last.y + last.height - chat.contentY - chat.height) <= 1, 1000, "a short conversation at its bottom");
        compare(hers.opacity, 1, "low in her part: not faded"); verify(his.opacity > 0.99, "his before it: " + his.opacity);
        if (d.tag !== "car") return;
        // over her face from under her bar, her chat is her face to a tap: on her words or above them, a turning to her, once
        Presenter.hostAsks = true;
        try {
            asked.clear();
            mouseClick(herBubble);
            mouseClick(chat, chat.width / 2, 45); // under her bar
            const heard = () => { let n = 0; for (let i = 0; i < asked.count; ++i) n += asked.signalArguments[i][0] === "hear"; return n; };
            compare(heard(), 2, "two taps, each told once");
            // a press on a card's option in her chat is the card's: no turning to her
            fake.push({ card: q("open") });
            tryVerify(() => drawn("confirm-r-7"));
            settle();
            asked.clear();
            fake.clearCalls();
            const no = findChild(drawn("confirm-r-7"), "opt:no");
            mouseClick(no);
            tryVerify(() => fake.calls().length === 1, 3000, "the option pressed");
            compare(heard(), 0, "a card's option is the card's");
        } finally { Presenter.hostAsks = false; }
    }

    function test_34_herChatSlidesToTheNewestLine() {
        fresh();
        const chat = findChild(car, "chat");
        for (let k = 0; k < 6; k++) fake.push({ replyDone: { said: "Line " + k + " of hers, long enough to take a line or two of her chat." } });
        tryVerify(() => chat.count >= 6 && !chat.settling && !chat.gliding && chat.atYEnd, 3000, "settled at the newest");
        fake.push({ replyDone: { said: "One more of hers, a line or two." } });
        const top = () => { const it = chat.itemAtIndex(chat.count - 1); return it ? it.y - chat.contentY : NaN; }; // as seen
        tryVerify(() => chat.gliding && !isNaN(top()), 1000, "it slides, the newest line made");
        const mid = top();
        tryVerify(() => !chat.gliding, 1000, "the slide ends");
        verify(chat.atYEnd, "at the newest");
        const end = top();
        verify(mid > end + 1 && mid < chat.height + 20, "mid-slide the newest line on its way up: " + end + " < " + mid + " < " + chat.height);
        // the person's finger: the slide stops there and nothing takes the view back
        fake.push({ replyDone: { said: "And another, while the person reaches for it." } });
        tryVerify(() => chat.gliding, 1000, "it slides again");
        chat.movementStarted();
        verify(!chat.gliding, "a finger stops it");
        chat.movementEnded();
        // far away: a jump. A long answer at once (the news), more than three of her chat's parts: its end shown at once
        verify(!chat.follow, "left where the finger stopped it");
        let said = "Here are the headlines.";
        for (let k = 0; k < 14; k++) said += " From The Guardian, a long headline about the day's events, number " + k + ", read out.";
        fake.push({ replyDone: { said: said } });
        tryVerify(() => chat.count > 0 && Presenter.conversation[chat.count - 1].text === said);
        wait(60);
        verify(chat.itemAtIndex(chat.count - 1).height > 3 * chat.height, "longer than three of her chat's parts");
        verify(!chat.gliding && chat.atYEnd, "far: jumped to the newest");
    }
    // her real core's recording of a confirm's events (nina-controller, s-6cc9d47a steps/question-card-events.jsonl):
    // each line as her panel tells it, the view after it
    function test_31_herRealCoresRecordingOfACard() {
        fresh();
        const ev = fixtures.jsonl("question-card-events.jsonl");
        compare(ev.length, 7, "the recording");
        const ids = () => cards().map(l => l.card.card + ":" + l.card.state);
        const step = (k, want, what) => { fake.push({ card: ev[k] }); tryVerify(() => JSON.stringify(ids()) === JSON.stringify(want), 3000, what + ": " + JSON.stringify(ids())); };
        step(0, ["confirm-q-1:open"], "1 she asks");
        tryVerify(() => drawn("confirm-q-1"));
        compare(findChild(drawn("confirm-q-1"), "question").text, "May I play the radio?");
        compare(labels(drawn("confirm-q-1")), ["Yes, this once", "No", "Always for this"]);
        step(1, ["confirm-q-1:answered"], "2 answered");
        tryVerify(() => drawn("confirm-q-1") && findChild(drawn("confirm-q-1"), "state").visible);
        compare(findChild(drawn("confirm-q-1"), "state").text, "Chosen: Yes, this once (tapped)");
        step(2, ["confirm-q-1:answered", "confirm-q-2:open"], "a second question");
        step(3, ["confirm-q-1:answered"], "4 the car drives: off her screen");
        step(4, ["confirm-q-1:answered", "confirm-q-2:open"], "5 it stands: back, the same card in its place");
        step(5, ["confirm-q-1:answered"], "4 again");
        step(6, ["confirm-q-1:answered", "confirm-q-3:open"], "a third question while the second is away");
        fake.push({ card: ev[4] }); // the second back again: in its place, before the third
        tryVerify(() => JSON.stringify(ids()) === JSON.stringify(["confirm-q-1:answered", "confirm-q-2:open", "confirm-q-3:open"]), 3000, JSON.stringify(ids()));
        tryVerify(() => drawn("confirm-q-3"));
        tryVerify(() => !findChild(car, "chat").gliding, 1000, "her chat settled at the new card"); // a tap lands then
        fake.clearCalls();
        mouseClick(findChild(drawn("confirm-q-3"), "opt:no"));
        tryVerify(() => fake.calls().some(x => x.action === "choice_answer"));
        compare(JSON.parse(fake.calls().find(x => x.action === "choice_answer").arg), { card: "confirm-q-3", generation: "q-3", option: "no" });
    }

    // her picture in the screen's scheme (the owner, 31 December 2026): her ground, and her glow's and shadow's, is the
    // System UI's (Solarized dark by night, light by day: Presenter.screenMode, as the System UI shows it), a border of it
    // round her picture that the shader reaches into, so her window meets the System UI's screen with no line; the old
    // edge fade gives way to it. A desk's face has no such edge.
    function test_40_herPictureFlowsFromTheSystemUisGround() {
        const was = Presenter.screenMode;
        Presenter.screenMode = "night";
        car = createTemporaryObject(carC, tc);
        const view = findChild(car, "view-nina"), gl = findChild(car, "face-gl"), e = findChild(car, "edge-fade");
        verify(e && gl, "her picture's edge and her shader");
        tryVerify(() => findChild(car, "face").status === Image.Ready, 3000);
        compare(gl.lit, 1, "the scheme, in the car");
        verify(!e.visible, "the edge fade gives way to the scheme");
        verify(view.border > 0, "a border of the scheme: " + view.border);
        verify(gl.mapToItem(view, 0, 0).x < view.border, "her shader reaches into the border");
        tryVerify(() => Qt.colorEqual(gl.bg, "#002b36"), 2000, "night: Solarized dark, " + gl.bg);
        Presenter.screenMode = "day";
        tryVerify(() => Qt.colorEqual(gl.bg, "#fdf6e3"), 2000, "day: Solarized light, " + gl.bg);
        const desk = createTemporaryObject(deskFaceC, tc);
        wait(300);
        const d = findChild(desk, "edge-fade");
        verify(d && !d.visible, "a desk's face has no such edge");
        Presenter.screenMode = was;
    }

    // her light always has a value (ivx-image and revisor, 31 December 2026: on the owner's VM her face was black inside
    // her outline: "Cannot read property 'exposure' of undefined", the shader's exposure left 0): started with no panel,
    // then a stand-in with its own face folder, by day and by night, asleep and awake: no warning of anything undefined,
    // the shader's exposure, rim and glow above 0, and the middle of her face not black
    function test_41_herLightAlwaysHasAValue() {
        failOnWarning(/undefined|TypeError/);
        const was = Presenter.screenMode;
        Presenter.screenMode = "day";
        fake.drop();
        car = createTemporaryObject(carC, tc);
        wait(1500);                                                  // no panel yet
        fake.up();
        tryVerify(() => Presenter.up, 5000);
        const dir = String(Presenter.assets).replace(/^file:\/\//, "").replace(/\/?$/, "/") + "personas/contact";
        fake.push({ personas: { personas: [{ name: "nina", said: "Nina" },
            { name: "elio", said: "Elio", standsIn: true, here: true, voice: "Enceladus", face: dir, credit: "Elio · invented · AI-generated" }] } });
        tryCompare(Presenter.standIn, "said", "Elio");
        tryCompare(findChild(car, "face"), "status", Image.Ready);
        const view = findChild(car, "view-nina"), gl = findChild(car, "face-gl");
        for (const mode of ["day", "night"]) {
            Presenter.screenMode = mode;
            for (const st of [asleepWith({ awake: true, mind: true }), asleepWith({ mind: true })]) {
                liveStatus(st);
                wait(800);                                           // the ground's fade, her eyes
                const what = mode + (st.awake ? " awake" : " asleep");
                compare(gl.lit, 1, what + ": the scheme");
                verify(gl.exposure > 0.3, what + ": exposure " + gl.exposure);
                verify(gl.rimIntensity > 0 && gl.glowAmount > 0, what + ": rim " + gl.rimIntensity + ", glow " + gl.glowAmount);
                const img = grabImage(car), c = img.pixel(Math.round(car.width / 2), Math.round(car.height * 0.42));
                verify(c.r + c.g + c.b > 0.25, what + ": the middle of her face is not black: " + c);
            }
        }
        fake.push({ personas: { personas: [{ name: "nina", said: "Nina", here: true }] } });
        tryVerify(() => !Presenter.standIn.said, 2000, "nobody stands in");
        Presenter.screenMode = was;
    }

    // her head never moves in one step (the owner, 31 December 2026, on the VM: "she's jerking the head ... like she's
    // skipping some steps"): as she wakes, listens, speaks, stops and falls asleep, her head never moves faster than 0.4%
    // of her panel in 33 ms, however long a frame took (her drift's phase once jumped when its speed changed, her
    // listening lean came at once: a jump counts whole in any frame)
    function test_42_herHeadNeverMovesInOneStep() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        const view = findChild(car, "view-nina");
        tryCompare(findChild(car, "face"), "status", Image.Ready);
        let last = view.ox, at = Date.now(), most = 0, steps = 0;
        const watch = () => {
            const now = Date.now();
            most = Math.max(most, Math.abs(view.ox - last) * 33 / Math.max(33, now - at));
            last = view.ox; at = now; steps++;
        };
        view.oxChanged.connect(watch);
        const awake = asleepWith({ awake: true, mind: true });
        for (const st of [awake, asleepWith({ awake: true, mind: true, hearing: true }), awake,
                          asleepWith({ awake: true, mind: true, speaking: true }), awake,
                          asleepWith({ awake: true, mind: true, hearing: true }), asleepWith({ awake: true, mind: true, speaking: true }),
                          asleepWith({ mind: true }), awake]) {
            liveStatus(st);
            wait(700);
        }
        view.oxChanged.disconnect(watch);
        verify(steps > 30, "her head moved: " + steps + " frames");
        verify(most <= 0.004, "never faster than 0.4% of her panel in 33 ms: " + most.toFixed(4));
    }

    // A tap on her orb, the bubble that pulses beside her name, wakes her (the owner, 28 December 2026, on the car: "clicking
    // on ... the pulsing bubble, doesn't wake her up. It should. It's like it was on the Nina live"): pressed where it is
    // drawn, at the car's scale, her host is told once that a hand turned to her, her microphone is switched on when it is
    // off, and she is woken; on, it stays on, asleep or awake (Live's orb only wakes). CONTROL: a tap on her face below it
    // only turns to her, as before.
    function test_41_aTapOnHerOrbWakesHer() {
        car = createTemporaryObject(carC, tc);
        tryVerify(() => Presenter.up);
        Presenter.hostAsks = true;
        waitForRendering(car);
        const orb = findChild(car, "car-orb");
        verify(orb.visible && orb.width >= 40 && orb.height >= 40, "her orb drawn: " + orb.width + "x" + orb.height);
        verify(inside(orb), "inside the panel");
        const c = orb.mapToItem(car, orb.width / 2, orb.height / 2);
        const tap = () => mouseClick(car, c.x, c.y);              // the screen at her orb's middle, whatever is on top there
        const was = !!Presenter.prefs.mic;
        const woke = () => fake.calls().filter(x => x.call === "Do" && x.action === "wake").length;
        const switched = on => fake.calls().filter(x => x.call === "SetPrefs" && x.mic === on).length;
        const heard = () => { let n = 0; for (let i = 0; i < asked.count; ++i) n += asked.signalArguments[i][0] === "hear"; return n; };
        fake.push({ status: { awake: false } });
        tryCompare(Presenter.status, "awake", false);
        if (was) { Presenter.setPrefs({ mic: false }); tryCompare(Presenter.prefs, "mic", false); }
        fake.clearCalls(); asked.clear();
        tap();                                                    // off, asleep
        tryVerify(() => woke() === 1, 3000, "off and asleep: she is woken: " + JSON.stringify(fake.calls()));
        tryCompare(Presenter.prefs, "mic", true, 3000, "and her microphone switched on");
        compare(heard(), 1, "her host told once that a hand turned to her");
        fake.clearCalls(); asked.clear();
        tap();                                                    // on, asleep
        tryVerify(() => woke() === 1, 3000, "on and asleep: she is woken");
        compare(switched(false), 0, "and her microphone stays on");
        compare(heard(), 1);
        fake.push({ status: { awake: true } });
        tryCompare(Presenter.status, "awake", true);
        fake.clearCalls(); asked.clear();
        tap();                                                    // on, awake
        tryVerify(() => woke() === 1, 3000, "on and awake: woken again, as Live's orb");
        compare(switched(false), 0, "her orb never switches her microphone off");
        compare(!!Presenter.prefs.mic, true);
        fake.push({ status: { awake: false } });
        tryCompare(Presenter.status, "awake", false);
        fake.clearCalls(); asked.clear();
        const face = findChild(car, "view-nina");
        mouseClick(face, face.width / 2, face.height * 0.4);
        compare(heard(), 1, "CONTROL: her face tapped turns to her");
        wait(200);
        compare(woke(), 0, "CONTROL: and does not wake her");
        if (!was) { Presenter.setPrefs({ mic: false }); tryCompare(Presenter.prefs, "mic", false); }   // as it was
        Presenter.hostAsks = false;
    }
}
