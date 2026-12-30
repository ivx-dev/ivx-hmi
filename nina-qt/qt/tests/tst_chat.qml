// Her chat as the eye sees it (Chat.qml, Presenter's lines), at the car's size and at a desk's: every line's place on the
// screen in each frame drawn, through hearings and replies that interleave as they did in the car (28 and 29 December 2026:
// a hearing over her voice while she goes on, a barge-in whose words are settled shorter, her own voice heard and taken
// back, a transcript that comes late); and how much is seen of a line at each height. Every word here is invented.
import QtQuick
import QtQuick.Window
import QtTest
import Nina

TestCase {
    id: tc
    name: "Chat"
    when: windowShown
    visible: true
    width: 450; height: 800

    Component { id: carC; CarPanel { width: 320; height: 400 } }
    Component { id: deskC; Panel { width: 450; height: 800 } }
    Component { id: blackC; Rectangle { color: "black"; z: -1 } }
    property var panel: null
    property var chat: null

    function sizes() { return [{ tag: "car 320x400", c: carC }, { tag: "desk 450x800", c: deskC }]; }
    function fresh(d) {
        fake.write({ drop: ["host", "weather"], openGuest: "" }); // no card open over her
        fake.drop(); fake.setConversation([]); fake.up();
        panel = createTemporaryObject(d.c, tc);
        tryVerify(() => Presenter.up && Presenter.conversation.length === 0, 5000, "a fresh conversation");
        chat = findChild(panel, "chat");
        verify(!chat.visible || chat.count === 0);
    }

    // ---- where every line is, frame by frame
    Rectangle { id: ticker; width: 1; height: 1; NumberAnimation on x { from: 0; to: 100; duration: 1000; loops: Animation.Infinite } } // a frame each 16 ms, whatever moves
    property bool watching: false
    property var seenY: ({})      // a line's place when last seen
    property var firstSeen: []    // the lines, in the order they were first drawn
    property var faults: []
    property double then: 0
    property int frames: 0
    property int late: 0
    property real most: 0
    // a line, across frames: whose it is and its first word (each line here has its own); a list drawn anew has no other name for it
    function key(it) { return (it.mine ? "you:" : "nina:") + String(it.modelData.text).split(" ")[0]; }
    function look() {
        if (!watching) return;
        const now = Date.now(), dt = now - then;
        then = now;
        frames++;
        if (dt > 50) late++;
        const at = {};
        let above = -1e9, before = "";
        for (let k = 0; k < chat.count; k++) {
            const it = chat.itemAtIndex(k);
            if (!it) continue;
            const y = it.mapToItem(chat, 0, 0).y, id = key(it);
            if (y >= chat.height || y + it.height <= 0) continue; // out of its part
            at[id] = y;
            if (y < above) faults.push("order: " + id + " drawn above " + before);
            above = y; before = id;
            const was = seenY[id];
            if (was !== undefined) {
                if (y > was + 0.5) faults.push("down: " + id + " by " + (y - was).toFixed(1));
                // up in small steps: a slide starts at 0.8 px a ms at most (Chat.slide) and two may add up for a moment: 1.5 px a ms
                // of the frame, 24 px in a frame of 16 ms, less than one row of her words (26): a row is never jumped. A frame
                // later than 50 ms is the machine's: its step is not judged
                if (dt <= 50) most = Math.max(most, (was - y) / Math.max(dt, 16) * 16);
                if (dt <= 50 && was - y > 1.5 * Math.max(dt, 16)) faults.push("jump: " + id + " up by " + (was - y).toFixed(1) + " in " + dt + " ms");
            } else {
                for (const other of firstSeen) // its place is under every line that was there before it
                    if (at[other] !== undefined && at[other] > y) faults.push("place: " + id + " came above " + other);
                firstSeen.push(id);
            }
        }
        for (const id in seenY) // a line under one of the frame before is still under it
            for (const other in seenY)
                if (at[id] !== undefined && at[other] !== undefined && (seenY[id] < seenY[other]) !== (at[id] < at[other])) faults.push("order: " + id + ", " + other);
        seenY = at;
    }
    Connections { target: tc.Window.window; function onAfterAnimating() { tc.look(); } }

    // the events, [ms to wait after it, the event]: her words come a piece at a time, a transcript grows as it is heard
    function said(words, ms) { return words.map(w => [ms || 45, { said: { text: w + " " } }]); }
    function heard(seq, words) { return words.map((w, i) => [50, { interim: { seq: seq, text: words.slice(0, i + 1).join(" ") } }]); }
    function words(name, n) { const o = ["lantern", "over", "the", "harbour", "wall", "and", "a", "small", "boat"]; return [name].concat(Array.from({ length: n - 1 }, (_, i) => o[i % o.length])); }
    function story() {
        const reply = words("Bravo", 22), more = words("Foxtrot", 18), own = words("Echo", 26), long = words("Charlie", 24);
        return [].concat(
            [[10, { status: { awake: true, mind: true } }], [30, { vadStart: { seq: 1 } }]], heard(1, words("Alpha", 9)),
            [[5, { heard: { seq: 1, text: words("Alpha", 9).join(" ") } }], [300, { turn: { text: words("Alpha", 9).join(" ") } }]],
            said(reply.slice(0, 12)),
            // over her voice: drawn from her pause on, her own words among theirs, while hers go on
            [[60, { vadStart: { seq: 2, tentative: true } }], [40, { bargePause: { seq: 2 } }]],
            heard(2, long.slice(0, 7)), said(["golf"].concat(reply.slice(12))), heard(2, long),
            // a barge-in: hers stripped, three words left; her reply to it, under it
            [[2, { bargeIn: { seq: 2, heard: long.join(" ") } }], [2, { heard: { seq: 2, text: long.join(" ") } }],
             [400, { turn: { text: "Charlie wait please" } }]],
            said(words("Delta", 14)), [[250, { replyDone: { said: words("Delta", 14).join(" ") } }]],
            // the late transcript of that hearing, longer again, hers under it already
            [[300, { heard: { seq: 2, text: words("Charlie", 14).join(" "), late: true } }]],
            // her own voice heard, six rows of it, and taken back while she speaks, words of hers under it
            [[30, { vadStart: { seq: 3 } }]], heard(3, words("Hotel", 6)), [[2, { heard: { seq: 3, text: words("Hotel", 6).join(" ") } }], [250, { turn: { text: words("Hotel", 6).join(" ") } }]],
            said(more.slice(0, 8)), [[20, { vadStart: { seq: 4, tentative: true } }], [20, { bargePause: { seq: 4 } }]], heard(4, own),
            said(more.slice(8, 13)), [[120, { echo: { seq: 4, text: own.join(" ") } }]], said(more.slice(13)), [[250, { replyDone: { said: more.join(" ") } }]],
            // a hearing that ends empty, words not for her, and a last exchange at once
            [[30, { vadStart: { seq: 5 } }], [100, { heard: { seq: 5, text: "" } }]],
            [[30, { vadStart: { seq: 6 } }]], heard(6, words("India", 5)), [[2, { heard: { seq: 6, text: words("India", 5).join(" ") } }], [150, { aside: { text: words("India", 5).join(" ") } }]],
            [[2, { turn: { text: words("Juliet", 12).join(" ") } }], [900, { replyDone: { said: words("Kilo", 30).join(" ") } }]]);
    }
    function test_1_aLineKeepsItsPlaceAndOnlySlidesUp_data() { return sizes(); }
    function test_1_aLineKeepsItsPlaceAndOnlySlidesUp(d) {
        let tries = [];
        for (let t = 0; t < 3; t++) {
            fresh(d);
            for (let k = 0; k < 4; k++) { fake.push({ turn: { text: "ask" + k + " " + words("x", 5).join(" ") } }); fake.push({ replyDone: { said: "told" + k + " " + words("y", 9).join(" ") } }); }
            tryVerify(() => chat.count >= 8 && !chat.gliding, 3000, "a conversation before it");
            wait(300);
            seenY = {}; firstSeen = []; faults = []; frames = late = 0; most = 0; then = Date.now();
            watching = true;
            for (const [ms, e] of story()) { fake.push(e); wait(ms); }
            wait(500);
            watching = false;
            verify(frames > 100, "drawn: " + frames);
            // a line that went down or changed its place is a fault at once; a step too large, or frames that came late, may be a
            // busy machine's: tried again, three times in all
            const steps = faults.length > 0 && faults.every(f => f.startsWith("jump"));
            if (faults.length && !steps || !faults.length && late <= 0.2 * frames) break;
            tries.push(late + " of " + frames);
        }
        console.info(d.tag + ": " + frames + " frames, " + late + " late, the largest step " + most.toFixed(1) + " px in 16 ms");
        compare(faults.length, 0, faults.length + " faults: " + faults.slice(0, 12).join("; "));
        if (tries.length === 3) skip("this machine gave its frames late three times: " + tries.join("; "));
        verify(chat.atYEnd, "at the newest");
        const last = chat.itemAtIndex(chat.count - 1);
        compare(key(last), "nina:Kilo");
        verify(last.mapToItem(chat, 0, last.height).y <= chat.height + 0.5, "whole, or its end, in her chat's part");
    }
    // The person's words, heard while she speaks, are not held at the bottom: what she says after them is under them, not in the
    // line above. Taken back, hers is one to the eye again, no gap in it
    function test_2_herWordsAfterTheirsAreUnderTheirs_data() { return sizes(); }
    function test_2_herWordsAfterTheirsAreUnderTheirs(d) {
        fresh(d);
        fake.push({ turn: { text: "Alpha" } });
        for (const w of ["Bravo ", "is a word", " for the let"]) fake.push({ said: { text: w } });
        fake.push({ bargePause: { seq: 2 } });
        fake.push({ interim: { seq: 2, text: "Charlie" } });
        fake.push({ said: { text: "ter " } });   // the rest of a word begun before theirs: in its line
        fake.push({ said: { text: "B" } });      // after a space: a word of its own, under theirs
        fake.push({ said: { text: "ee" } });     // the rest of that word
        fake.push({ interim: { seq: 2, text: "Charlie comes" } });
        fake.push({ said: { text: ", they say." } });
        const texts = () => Presenter.conversation.map(l => l.who + ":" + l.text);
        compare(texts(), ["you:Alpha", "nina:Bravo is a word for the letter", "you:Charlie comes", "nina:Bee, they say."]);
        fake.push({ replyDone: { said: "Bravo is a word for the letter Bee, they say!" } });
        compare(texts()[3], "nina:Bee, they say!", "her whole reply told: its rest in its last line, none of it twice");
        compare(texts().length, 4);
        tryVerify(() => chat.count === 4 && !chat.gliding, 3000);
        fake.push({ echo: { seq: 2, text: "" } });
        compare(texts(), ["you:Alpha", "nina:Bravo is a word for the letter", "nina:Bee, they say!"]);
        tryVerify(() => chat.count === 3 && !chat.gliding, 3000);
        wait(50);
        const a = findChild(chat.itemAtIndex(1), "text"), b = findChild(chat.itemAtIndex(2), "text");
        fuzzyCompare(a.mapToItem(chat, 0, a.height).y, b.mapToItem(chat, 0, 0).y, 0.6, "its two parts row under row");
        // nothing between: one line that grows
        fake.push({ turn: { text: "Delta" } });
        fake.push({ said: { text: "Echo " } }); fake.push({ said: { text: "Foxtrot" } });
        compare(texts().slice(-1)[0], "nina:Echo Foxtrot");
    }

    // A bare "Stop." that cut her is done (her core's stop_done, typed as the person's turn; the car, 30 December 2026):
    // their line, once, closed, and no line of hers waits for it; the next words are a line of their own. Both ways: the
    // transcript's barge-in drew it first, or the device's word alone. CONTROL: without that turn the next words join it.
    function test_6_aStopThatCutHerIsALineOfItsOwn_data() { return sizes(); }
    function test_6_aStopThatCutHerIsALineOfItsOwn(d) {
        const texts = () => Presenter.conversation.map(l => l.who + ":" + l.text);
        const story = (stopTurn, barge) => {
            fresh(d);
            fake.push({ turn: { text: "Alpha" } });
            for (const w of ["Bravo ", "is a word", " for the let"]) fake.push({ said: { text: w } });
            if (barge) {
                fake.push({ bargePause: { seq: 2 } });
                fake.push({ interim: { seq: 2, text: "Stop" } });
                fake.push({ bargeIn: { seq: 2, heard: "Stop." } });
            }
            if (stopTurn) fake.push({ turn: { text: "Stop." } }); // stop_done
            fake.push({ vadStart: { seq: 3 } });
            fake.push({ interim: { seq: 3, text: "Go on" } });
            fake.push({ heard: { seq: 3, text: "Go on." } });
        };
        story(true, true);
        compare(texts(), ["you:Alpha", "nina:Bravo is a word for the let", "you:Stop.", "you:Go on."], "the transcript's way");
        fake.push({ turn: { text: "Go on." } });
        fake.push({ said: { text: "Charlie" } });
        compare(texts(), ["you:Alpha", "nina:Bravo is a word for the let", "you:Stop.", "you:Go on.", "nina:Charlie"]);
        story(true, false);
        compare(texts(), ["you:Alpha", "nina:Bravo is a word for the let", "you:Stop.", "you:Go on."], "the device's way");
        story(false, true);
        verify(texts().length === 3 && texts()[2].indexOf("Stop") === 4 && texts()[2].indexOf("Go on") > 0,
               "CONTROL: without the stop's turn the next words join its line: " + texts());
    }

    // ---- how much is seen at each height. In white rows on black, one line each: the brightest of each line's band
    function test_3_herWordsRiseToNinetyPercent_data() { return sizes(); }
    function test_3_herWordsRiseToNinetyPercent(d) {
        fresh(d);
        for (let k = 0; k < 20; k++) fake.push({ replyDone: { said: "Hill " + k } });
        tryVerify(() => chat.count >= 20 && !chat.gliding, 3000);
        wait(400);
        findChild(panel, d.c === carC ? "car-bar" : "top").opacity = 0; // over its upper part: not her words
        createTemporaryObject(blackC, chat.parent, { width: chat.parent.width, height: chat.parent.height });
        waitForRendering(chat);
        const img = grabImage(panel), points = [], x0 = chat.mapToItem(panel, 0, 0).x; // the panel lies at the window's corner
        for (let k = 0; k < chat.count; k++) {
            const it = chat.itemAtIndex(k), y = it ? it.mapToItem(panel, 0, 0).y : -1;
            if (!it || it.mapToItem(chat, 0, it.height / 2).y <= 0 || it.mapToItem(chat, 0, it.height).y > chat.height + 1) continue;
            let most = 0;
            for (let py = Math.ceil(Math.max(y, chat.mapToItem(panel, 0, 0).y)); py < y + it.height; py++) for (let px = x0; px < x0 + 70; px++) most = Math.max(most, img.red(px, py));
            // its height on her screen: 0 her bottom, 1 her top
            points.push({ up: 1 - it.mapToItem(panel, 0, it.height / 2).y / panel.height, seen: most / 255 });
        }
        const say = points.map(p => Math.round(p.up * 100) + "%: " + p.seen.toFixed(2)).join(", ");
        console.info(d.tag + ": " + say);
        verify(points.length >= 6, "lines drawn: " + say);
        verify(points[0].up > 0.82, "her words go on up to about 90% of her screen: " + say);
        const full = Math.max(...points.map(p => p.seen));
        verify(full > 0.8, "read at the bottom: " + say);
        for (const p of points) {
            if (p.up <= 0.55) verify(p.seen >= 0.95 * full, "whole for the way up to over half: " + say);
            if (p.up <= 0.70) verify(p.seen >= 0.6 * full, "well read at 70%: " + say);
            if (p.up >= 0.88) verify(p.seen <= 0.35 * full, "almost gone at 90%: " + say);
        }
        for (let k = 1; k < points.length; k++) verify(points[k].seen >= points[k - 1].seen - 0.05, "fainter the higher: " + say);
        // the profile itself, whatever renderer draws it, on her screen's heights
        const at = (up) => chat.seen(chat.mapFromItem(panel, 0, panel.height * (1 - up)).y);
        verify(at(0.84) > 0, "at 84%, just under the car's bar: " + at(0.84));
        verify(at(0.90) <= 0.2, "at 90%: " + at(0.90));
        verify(at(0.80) >= 0.5, "at 80%: " + at(0.80));
        compare(at(0.60), 1, "at 60%"); compare(at(0.3), 1);
    }
    // a tall line of hers fades row by row (the shader; the software renderer has none: skipped there)
    function test_4_aTallAnswerFadesRowByRow_data() { return sizes(); }
    function test_4_aTallAnswerFadesRowByRow(d) {
        fresh(d);
        if (!chat.masks) skip("the software renderer: no shader");
        fake.push({ replyDone: { said: words("Mountain", 220).join(" ") } });
        tryVerify(() => chat.count === 1 && !chat.gliding && chat.itemAtIndex(0).height > chat.height, 3000);
        findChild(panel, d.c === carC ? "car-bar" : "top").opacity = 0;
        createTemporaryObject(blackC, chat.parent, { width: chat.parent.width, height: chat.parent.height });
        wait(100);
        const img = grabImage(panel), o = chat.mapToItem(panel, 0, 0), f = chat.fade;
        for (const y of [0, Math.round(f / 2) - 13, Math.round(f) + 5]) { // a row of hers and its gap: as faint as its place says
            let m = 0;
            for (let py = Math.round(o.y) + y; py < Math.round(o.y) + y + 27; py++) for (let px = o.x; px < o.x + 150; px++) m = Math.max(m, img.red(px, py) / 255);
            verify(m <= chat.seen(y + 27) + 0.06 && m >= 0.8 * chat.seen(y), "at " + y + " of her chat's part: " + m + ", its fade " + chat.seen(y) + " to " + chat.seen(y + 27));
        }
    }
    // Nothing of her words behind her name, her state and her buttons (the car's guest, 29 December 2026: a fading row ran
    // through "here"), and whole again as far up as before (69% of the height in the car). Her bar out of sight, black behind her
    // words from her screen's top: a pixel that is lit above her bar's lower edge is a word's. CONTROL: her chat's part from
    // 0.0825 of the height alone, 22 px over that edge
    function test_5_nothingBehindHerNameAndButtons_data() { return sizes(); }
    function test_5_nothingBehindHerNameAndButtons(d) {
        fresh(d);
        const bar = findChild(panel, d.c === carC ? "car-bar" : "top"), edge = bar.mapToItem(panel, 0, bar.implicitHeight).y;
        verify(edge > 40 && edge < panel.height * 0.15, "her bar's lower edge: " + edge);
        bar.opacity = 0;
        const o = chat.parent.mapToItem(panel, 0, 0);
        createTemporaryObject(blackC, chat.parent, { x: -o.x, y: -o.y, width: panel.width, height: panel.height });
        const name = findChild(panel, "credit");
        if (name) name.opacity = 0;
        // from her chat's left as it is now: the car's glyphs move it
        const lit = (img, from, to) => { let m = 0; const x0 = Math.ceil(chat.mapToItem(panel, 0, 0).x); for (let y = from; y < to; y++) for (let x = x0; x < x0 + 150; x++) m = Math.max(m, img.red(x, y)); return m; };
        let under = 0;
        for (let k = 0; k < 4; k++) { // her words higher by some rows each time: other parts of a row at the edge
            fake.push({ replyDone: { said: words("Mountain", 80 + 3 * k).join(" ") } });
            tryVerify(() => chat.count === k + 1 && !chat.gliding, 3000);
            chat.follow = false;
            chat.contentY -= 6 * k;
            wait(60);
            const img = grabImage(panel);
            compare(lit(img, 0, Math.floor(edge)), 0, "above her bar's lower edge, " + edge);
            under = Math.max(under, lit(img, Math.ceil(edge), Math.round(edge) + 40));
        }
        // a new, short exchange stands clear of them, the person's bubble whole and read whole
        fresh(d);
        fake.push({ turn: { text: "Show me the doors." } });
        fake.push({ replyDone: { said: "All four doors are closed and unlocked." } });
        tryVerify(() => chat.count === 2 && !chat.gliding, 3000);
        const his = chat.itemAtIndex(0), top = his.mapToItem(chat, 0, 0).y;
        verify(top > chat.fade, "his bubble under the fade: " + top);
        verify(his.mapToItem(panel, 0, 0).y > edge + 20, "clear of the buttons");
        verify(under > 30, "CONTROL: her words are there, just under it: " + under);
        const at = (up) => chat.seen(chat.mapFromItem(panel, 0, panel.height * (1 - up)).y);
        verify(at(d.c === carC ? 0.69 : 0.59) > 0.99, "read whole as far up as before: " + at(0.69));
    }
}
