// node --test plugins/videos/test/ask_test.mjs: a player that does not answer is said, and asked again until it answers.
import {test} from "node:test"
import assert from "node:assert/strict"
import {Deaf, Retry, First, Again, unanswered, saying, kept, cardLook, reloaded} from "../web/ask.js"

test("a player that does not answer is said after a while, then loaded again while it is said", () => {
    assert.equal(unanswered(First, 0, ""), "", "not yet")
    assert.equal(unanswered(First + 1, 0, ""), "say")
    assert.equal(unanswered(First + 1, 0, Deaf), "", "said, not yet asked again")
    assert.equal(unanswered(First + Again + 1, 0, Deaf), "reload")
})

test("loaded again, it is asked again and again while nothing answers", () => {
    let begun = 0, trouble = "", reloads = 0
    for (let now = 0; now <= 10 * 60000; now += 400) {    // ten minutes of the page's 400 ms beat, the internet away
        const d = unanswered(now, begun, trouble)
        if (d === "say") trouble = Deaf
        if (d === "reload") { begun = now; reloads++ }     // open(): a new player, still said
    }
    assert.ok(reloads >= 12, "asked again " + reloads + " times in ten minutes")
})

test("another trouble is not hidden by asking again", () => {
    assert.equal(unanswered(First + Again + 1, 0, "YouTube stopped the film"), "")
})

test("with no player that asks again, the line says what helps; else as it is", () => {
    assert.equal(saying(Deaf, false), Retry)   // on Home, folded: nothing asks again
    assert.equal(saying(Deaf, true), Deaf)     // a player asks again
    assert.equal(saying("YouTube stopped the film", false), "YouTube stopped the film")
    assert.equal(saying("", false), "")
})

test("a player loaded once more keeps 'does not answer' said, whoever loads it", () => {
    assert.equal(kept(Deaf), Deaf)                       // the beat, or a press that found it stuck (offline, 2 January)
    assert.equal(kept("YouTube stopped the film"), "")   // about the player that goes
    assert.equal(kept(""), "")
})

test("offline: after a press, the page is never without its line", () => {
    // the page's beat as film.js runs it: a press at 60 s finds the player stuck after 8 s and loads it once more
    let begun = 0, trouble = "", silent = 0, wish = 0, answered = false
    for (let now = 0; now <= 120000; now += 400) {
        if (now === 60000) wish = now                                            // the person presses play
        const d = answered ? "" : unanswered(now, begun, trouble)
        if (d === "say") trouble = Deaf
        else if (d === "reload") { const was = trouble; begun = now; trouble = kept(was) }
        if (wish && now - wish > 8000) { wish = 0; const was = trouble; begun = now; trouble = kept(was) }   // revive()
        if (now > First && !trouble) silent += 400
    }
    assert.equal(silent, 0, "silent for " + silent + " ms after it was first said")
})

test("offline: Home's card pressed says why with a play button, not pause and loading", () => {
    assert.deepEqual(cardLook(true, true, Deaf, false, Deaf), {act: "play", line: Deaf})
    assert.deepEqual(cardLook(true, true, "", false, "Nina's own films"), {act: "pause", line: "loading…"}, "a press with the internet there")
    assert.deepEqual(cardLook(true, false, Deaf, true, "a film"), {act: "pause", line: "a film"}, "it plays: whatever was said")
    assert.deepEqual(cardLook(false, false, "", false, "Nina's own films"), {act: "play", line: "Nina's own films"})
})

test("offline: a press it did not answer is said at once, not 15 s later", () => {
    assert.equal(reloaded("", true), Deaf, "pressed, stuck: said now")
    assert.equal(reloaded("", false), "", "loaded again by itself before it was said: not yet")       // CONTROL
    assert.equal(reloaded(Deaf, false), Deaf)
    assert.equal(reloaded("YouTube stopped the film", false), "", "about the player that goes")
})
