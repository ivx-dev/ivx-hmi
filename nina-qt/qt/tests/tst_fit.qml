// The film of whoever is here in any area (FaceView film, one rule for every person): whole at its own proportion, its
// overflow cut where the area is narrower or wider, never stretched, and the head always whole: an area too wide or too
// narrow for that has the film scaled into it, in the middle.
import QtQuick
import QtTest
import Nina

TestCase {
    id: tc
    name: "Fit"
    when: windowShown
    visible: true
    width: 1000; height: 900

    Component { id: faceC; FaceView {} }

    function test_everyArea_data() {
        const all = { x: 0, y: 0, w: 1, h: 1 };
        return [ // the area; what is drawn of it ("" all); the part of the film that is seen, where it is worth a number
            { tag: "the desktop's upright", w: 450, h: 800, seen: { x: 0.1484, y: 0, w: 0.7031, h: 1 } }, // as it was: half its overflow at each side
            { tag: "the car's, 1280x400: her film whole", w: 320, h: 400, seen: all },
            { tag: "a car's of 1920x720: its sides cut", w: 480, h: 720, seen: { x: 1 / 12, y: 0, w: 5 / 6, h: 1 } },
            { tag: "its own, larger", w: 640, h: 800, seen: all },
            { tag: "wider than it", w: 370, h: 400, seen: { x: 0, y: 0, w: 1, h: 0.8649 } },
            { tag: "square", w: 400, h: 400, seen: { x: 0, y: 0, w: 1, h: 0.8 } },
            { tag: "wide", w: 910, h: 400, drawn: Qt.size(470.59, 400), seen: { x: 0, y: 0, w: 1, h: 0.68 } },
            { tag: "a strip", w: 200, h: 800, drawn: Qt.size(200, 416.67), seen: { x: 0.2, y: 0, w: 0.6, h: 1 } },
        ];
    }
    function test_everyArea(d) {
        const v = createTemporaryObject(faceC, tc, { width: d.w, height: d.h });
        const base = findChild(v, "face"), gl = findChild(v, "face-gl"), film = gl; // where the shader draws it
        tryCompare(base, "status", Image.Ready);
        const want = d.drawn || Qt.size(d.w, d.h);
        fuzzyCompare(film.width, want.width, 0.1); fuzzyCompare(film.height, want.height, 0.1);
        fuzzyCompare(film.x, (d.w - want.width) / 2, 0.6, "in the middle");
        const rig = base.parent; // the frames' own, where no shader runs: the same place
        compare(rig.width, film.width); compare(rig.height, film.height); compare(rig.x, film.x);
        fuzzyCompare(gl.org.x, d.seen.x, 0.001); fuzzyCompare(gl.org.y, d.seen.y, 0.001);
        fuzzyCompare(gl.vis.x, d.seen.w, 0.001); fuzzyCompare(gl.vis.y, d.seen.h, 0.001);
        // not stretched: a pixel of the film is as wide as it is high
        fuzzyCompare(film.width / (gl.vis.x * base.implicitWidth), film.height / (gl.vis.y * base.implicitHeight), 0.0001);
        const h = v.head, e = 0.0001;
        verify(gl.org.x <= h.x + e && gl.org.x + gl.vis.x >= h.x + h.width - e, "the head's sides are seen");
        verify(gl.org.y <= h.y + e && gl.org.y + gl.vis.y >= h.y + h.height - e, "and its top and chin");
    }
    // The mock that the owner chose the car's proportion on (28 December 2026) places the film so: as high as the area or as
    // wide, in the middle, from its top, and no larger than leaves the head's 0.68 in the area. The same numbers here, for
    // every area not narrower than the head (the mock has none).
    // where she looks (the owner, 31 Dec): full while she speaks, half while she listens and while she waits for the
    // reply, the middle asleep; a side only from a clear direction over the utterance
    function test_turnByTheFloor() {
        const v = createTemporaryObject(faceC, tc);
        compare(v.turnBy("SYSTEM", false, 0), 1);
        for (const f of ["USER", "BOTHs", "BOTHu"]) compare(v.turnBy(f, false, 60000), 0.5, f);
        for (const f of ["FREEs", "FREEu"]) {
            compare(v.turnBy(f, false, 1000), 0.5, f);              // waiting for the reply
            compare(v.turnBy(f, false, v.waitMs + 1), 0, f);        // then forward
        }
        compare(v.turnBy("SYSTEM", true, 0), 0);                    // asleep: the middle
        compare(v.turnBy("", false, 0), 0);
    }
    function test_sideOnlyWhenClear() {
        const v = createTemporaryObject(faceC, tc);
        compare(v.sideOf(8, 4.8, 0, 8), 1);      // the right, clearly
        compare(v.sideOf(8, -4.0, 8, 0), -1);    // the left, clearly
        compare(v.sideOf(3, 2.4, 0, 3), 0);      // too few readings
        compare(v.sideOf(10, 1.0, 2, 8), 0);     // its mean near the middle
        compare(v.sideOf(10, 3.5, 4, 6), 0);     // the readings split between both sides
    }

    function test_asTheMockPlacesIt() {
        const v = createTemporaryObject(faceC, tc), gl = findChild(v, "face-gl");
        tryCompare(findChild(v, "face"), "status", Image.Ready);
        for (const h of [400, 720]) for (let w = Math.ceil(h * 0.48); w <= 1000; w += 7) {
            v.width = w; v.height = h;
            let high = Math.max(h, w / 0.8);
            if (h / high < 0.68) high = h / 0.68;
            const wide = high * 0.8, at = w + "x" + h;
            // the whole film's size and place, from the part that is drawn and where
            fuzzyCompare(gl.width / gl.vis.x, wide, 0.01, at + ": its width");
            fuzzyCompare(gl.height / gl.vis.y, high, 0.01, at + ": its height");
            fuzzyCompare(gl.mapToItem(v, 0, 0).x - gl.org.x * wide, (w - wide) / 2, 1, at + ": its left"); // to a whole pixel
            fuzzyCompare(gl.mapToItem(v, 0, 0).y - gl.org.y * high, 0, 0.01, at + ": its top");
        }
    }
    // a head that is elsewhere in its film (a person's own, once one says it): the same rule holds it
    function test_aHeadElsewhere() {
        const v = createTemporaryObject(faceC, tc, { width: 500, height: 400, head: Qt.rect(0.5, 0.3, 0.4, 0.5) });
        const gl = findChild(v, "face-gl");
        tryCompare(findChild(v, "face"), "status", Image.Ready);
        verify(gl.org.y <= 0.3 && gl.org.y + gl.vis.y >= 0.8 && gl.org.y > 0, "its top is cut too: " + gl.org.y);
        v.width = 200; v.height = 480;
        verify(gl.org.x <= 0.5 && gl.org.x + gl.vis.x >= 0.9, "and its left: " + gl.org.x);
    }
}
