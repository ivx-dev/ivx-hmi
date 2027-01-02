// Films of YouTube's in Nina Live's video card (live/, NOTICE), whose player is YouTube's own, in a frame. What is shown is in
// films.json. A film is a picture that moves: it is seen only while the car is known to be parked. Its sound has a turn, as
// the radio's (plugins/common/PageSound.h): this page says what the player does, and is told what it is to do.
globalThis.__ninaTransport = {   // Live's card asks her nothing
    stream: () => new EventTarget(),
    call: async () => ({error: "not in a car"}),
    socket: () => { throw new Error("no sound here") },
}
await import("./live/nina-icons.js")
await import("./live/nina-cards.js")
const {dress} = await import("./live-look.js"), {sheet: hers} = await import("./live/nina-ui.js")
const {Deaf, unanswered, saying, kept, cardLook, reloaded} = await import("./ask.js")
dress(hers)     // Live's cards in the car's palettes, day and night

const main = document.querySelector("main")
const films = await (await fetch("films.json")).json()
const chosen = !ivx.named ? null : films.playlist ? {playlist: films.playlist} : films.video ? {video: films.video} : null

// On Home, collapsed, it is as the radio's card: the film's name and one button, and over them the small player while a film is
// on (YouTube's least is 200 x 200). The person's button puts it on and away; put away it is paused, and goes on where it was.
// One page may be moved between the card, the panel and the pane: `kind` changes, and the film goes on.
let kind = null, small = false
let on = false, name = "", start = false      // start: it is to play as soon as the player answers
let card = null, playing = false, said = 0, done = ivx.state.number ?? null, answered = false, begun = 0, trouble = ""
let back = false     // it was playing when it went out of sight or the car moved: it goes on when that is over. It keeps its turn
                     // of the sound: whoever takes that meanwhile (the radio) has it, and the film stays paused
let asked = 0        // when it was told to play, until it does
let wish = 0, anew = false   // since when it is to run and does not; the player was loaded a second time for that
let ran = false              // this player has played
let held = "", since = 0     // why nobody may see it or does: it is paused; since when
let unseen = false, away = 0 // nobody sees it; the moment between two places of a page that is moved does not count
const frame = () => card.shadowRoot.querySelector("iframe")
const say = what => { said = Date.now(); ivx.call(what).catch(() => {}) }   // "stop" comes when nobody answers it

// The film is as large as its shape allows: over one row with its buttons, or on a wide place in the middle, and they stand at its
// right. Nothing lies on it; the Frame's cross is in the corner of the row, or beside the film.
const Row = 40, Aside = 64
// Live's buttons have letters for signs, and the car's fonts draw those as coloured little pictures. So each is drawn here, in the button's own
// ink, by the letter it has at the moment (signs()); the letter stays, unseen.
const Speaker = "M3 9v6h4l5 5V4L7 9z", Signs = {
    "⏮": "M19 5l-9 7 9 7zM5 5h3v14H5z", "⏭": "M5 5l9 7-9 7zM16 5h3v14h-3z", "⏸": "M6 5h4v14H6zM14 5h4v14h-4z", "▶": "M8 5l11 7-11 7z",
    "🔊": Speaker + "M14 8.2a4.2 4.2 0 0 1 0 7.6zM16 4.6a8 8 0 0 1 0 14.8v-2a6 6 0 0 0 0-10.8z",
    "🔇": Speaker + "M14.4 10l1.3-1.3 2.3 2.3 2.3-2.3 1.3 1.3-2.3 2.3 2.3 2.3-1.3 1.3-2.3-2.3-2.3 2.3-1.3-1.3 2.3-2.3z",
}
const signs = of => { for (const b of of.querySelectorAll(".ctl button")) if (b.dataset.sign !== b.textContent) b.dataset.sign = b.textContent }
const ours = new CSSStyleSheet()
ours.replaceSync(`.ctl button { background: var(--ivx-surface) !important; color: var(--ivx-text) !important } .ctl button.main { background: var(--ivx-accent) !important; color: var(--ivx-accent-text) !important }
    ${Object.entries(Signs).map(([letter, path]) => `.ctl button[data-sign="${letter}"] { font-size: 0 !important }
    .ctl button[data-sign="${letter}"]::before { content: ""; display: inline-block; width: 24px; height: 24px; vertical-align: middle; background: currentColor; clip-path: path("${path}") }`).join("\n    ")}
    ha-card { background: var(--ivx-bg) !important; border: 0 !important; border-radius: 0 !important }
    iframe { inset: auto !important; left: var(--x) !important; top: var(--y) !important; width: var(--w) !important; height: var(--t) !important }
    .ctl { top: auto; height: ${Row}px !important; background: none !important } .ctl button { height: ${Row - 4}px !important; line-height: ${Row - 4}px !important }
    :host([small]) .ctl { display: none }
    :host([beside]) .ctl { left: calc(var(--x) + var(--w)) !important; top: 0; height: auto !important; flex-direction: column }
    :host([beside]) .ctl button { width: 48px; height: 44px !important; line-height: 44px !important }`)
function fit() {
    if (!card) return
    if (small) {        // its place is as high as it is: the card grows by it
        const w = Math.min(innerWidth, 356), t = Math.round(w * 200 / 356)
        card.toggleAttribute("beside", false)
        card.toggleAttribute("small", true)
        for (const [name, px] of Object.entries({x: (innerWidth - w) / 2, y: 0, w, t})) card.style.setProperty("--" + name, px + "px")
        return
    }
    const under = Math.min(innerWidth * 9 / 16, innerHeight - Row), beside = Math.min(innerHeight, (innerWidth - 2 * Aside) * 9 / 16)
    const aside = beside > under, high = Math.round(aside ? beside : under), wide = Math.min(innerWidth, Math.round(high * 16 / 9))
    card.toggleAttribute("small", false)
    card.toggleAttribute("beside", aside)
    const at = {x: (innerWidth - wide) / 2, y: (innerHeight - (aside ? 0 : Row) - high) / 2, w: wide, t: high}
    for (const [name, px] of Object.entries(at)) card.style.setProperty("--" + name, px + "px")
}
addEventListener("resize", fit)

function open() {
    card = document.createElement("nina-video-card")
    card.setConfig({...chosen, autoplay: false, mute: false, height: "100%"})
    card.shadowRoot.adoptedStyleSheets = [...card.shadowRoot.adoptedStyleSheets, ours]
    signs(card.shadowRoot)
    new MutationObserver(() => signs(its.shadowRoot)).observe(card.shadowRoot.querySelector(".ctl"), {childList: true, characterData: true, subtree: true})
    fit()
    const its = card
    card.shadowRoot.querySelector("[data-f=play]").addEventListener("click", () => {    // the card's own button, which tells the player itself
        wish = its.playing ? 0 : Date.now()
        anew = false
    })
    main.replaceChildren(card)
    playing = answered = ran = false
    begun = Date.now()
    ivx.look({begun})
    trouble = ""
}
function close() {
    card = null
    back = false
    held = ""
    start = anew = false
    asked = wish = 0
    if (small) on = false
    main.replaceChildren()
    if (playing) say("closed")
    playing = false
}
function hold() {
    if (playing) card.cmd("pauseVideo")
    back = on && (playing || back)
    wish = 0
}
function goOn() {
    if (!card || !back || held) return
    back = false
    asked = wish = Date.now()
    card.cmd("playVideo")
}
// Seen once in a guest: a player that knew its film, and stayed black and silent whatever it was told. It is loaded once more; if
// that does not help either, it is said, and the next press tries again.
function revive() {
    const stuck = wish && Date.now() - wish > 8000, deaf = start && !answered && Date.now() - begun > 15000
    if (held || !stuck && !deaf) return
    wish = 0
    if (anew) {
        start = back = false
        trouble = Deaf
        card.cmd("pauseVideo")      // no black picture that seems to play: on Home it is put away
        card.show(false)
        if (playing) say("paused")
        playing = false
        asked = 0
        if (small) on = false
    } else {
        if (playing) say("paused")
        const was = trouble
        open()
        trouble = reloaded(was, stuck)      // still said while the new one has not answered; after a press, said now
        start = anew = true
    }
    show()
}
// YouTube ends a film that plays when it does not trust who asks (seen after 44 s, "ump.spsrejectfailure"): its player stays
// black, and nothing but a new one plays again. That is said, and the person's press loads it; by itself it does not try again.
function ended() {
    const large = !small
    close()
    if (large) open()
    trouble = "YouTube stopped the film"
    show()
}
function turn() {
    const was = kind
    kind = ivx.kind
    small = kind === "card"
    on = !small || was !== null && goes()       // a film that was paused is put away as it comes to its card
    main.classList.toggle("small", small)
    if (small) return fit()
    main.style.height = ""
    ivx.look({act: "", on: false, off: false})
    fit()
}
function show() {
    if (kind !== ivx.kind) turn()
    const may = chosen && ivx.available
    if (may && ivx.typing && on && !card) open()
    if (!may && card) close()
    if (!document.hidden && (!small || ivx.seen)) {
        clearTimeout(away)
        away = 0
        unseen = false
    } else if (!unseen && !away) away = setTimeout(() => { away = 0; unseen = true; show() }, ivx.folded ? 0 : 400)
    const why = !card ? "" : (unseen ? "unseen " : "") + (ivx.typing ? "" : "moving ") + (on ? "" : "away")
    if (why !== held) {
        if (!held) since = Date.now()
        held = why
        card.style.visibility = ivx.typing && on ? "" : "hidden"       // at once: the player need not answer for it
        held ? hold() : goOn()
    }
    if (small) {
        main.style.height = card && on && ivx.typing ? Math.round(Math.min(innerWidth, 356) * 200 / 356) + "px" : "0"
        const look = cardLook(goes() && !waits(), loads(), trouble, playing, told() || name || "Nina's own films")
        ivx.look({act: !chosen ? "" : look.act, on: goes(), off: !ivx.available || !ivx.typing,
                  line: !chosen ? "none is set up in this car" : !ivx.typing ? "while the car is parked" : look.line})
    } else {
        ivx.look({line: !chosen ? "No film is set up in this car" : !ivx.typing ? "Films are shown while the car is parked" : told()})     // while it loads the player says so itself
    }
}
const loads = () => !held && (start || wish > 0)
const told = () => saying(trouble, card !== null && !held)   // no player that asks again: what helps is said
const goes = () => on && (playing || start || back || asked > 0)
const waits = () => small && held !== "" && unseen && !document.hidden      // scrolled away: pressed it is brought into view, and goes on
// The one button. What the person paused in the player itself stays in its place.
ivx.addEventListener("act", () => {
    if (goes() && waits()) return
    if (goes() && trouble === Deaf && !playing && card) {     // its button said play: asked once more, still said
        const was = trouble
        open()
        trouble = kept(was)
        start = anew = on = true
        return show()
    }
    if (goes()) {
        on = start = false
        asked = 0
        return show()
    }
    on = true
    anew = false
    if (!card) start = true
    else back = true
    show()
    goOn()
    show()
})

addEventListener("message", event => setTimeout(() => {     // after the card's own, which keeps `playing`: it listens later than this
    if (!card || event.source !== frame().contentWindow) return
    let told
    try { told = JSON.parse(event.data) } catch { return }
    const first = !answered
    answered = true
    // a player that never answered answers now: what was said is over. One that answers and stays black (revive) keeps it
    if (first && trouble === Deaf) { trouble = ""; show() }
    name = told.info?.videoData?.title || name
    if (start && !held) {
        start = false
        back = true
        goOn()
    }
    const state = told.info?.playerState
    if (state === 1 || state === 2 || told.event === "onError") wish = 0        // 3, it loads: not yet
    if (state === 1) { anew = false; ran = true }
    if (ran && told.info?.videoData?.errorCode) return ended()
    if (told.event === "onError") trouble = "YouTube does not play this film here"
    else if (card.playing) trouble = ""
    if (card.playing) asked = 0
    if (card.playing !== playing) {
        playing = card.playing
        if (playing || !held || !back) say(playing ? "playing" : "paused")
    }
    show()
}))
ivx.addEventListener("state", () => {
    show()
    const {order, number} = ivx.state
    if (done === null || !number) return void (done = number ?? null)       // an order from before this page is nobody's
    if (number === done) return
    done = number
    if (!card) return
    if (order === "stop") {        // somebody else has the sound: it stays paused, and is put away on Home
        if (small) on = false
        start = back = false
        asked = wish = 0
        card.cmd("pauseVideo")
        return show()
    }
    if (order === "play" && held) {      // what had interrupted it is over, and nobody sees it
        back = on
        return
    }
    wish = order === "play" ? Date.now() : 0
    card.cmd(order === "play" ? "playVideo" : "pauseVideo")
})
// Left, folded away or behind another card it is hidden and not closed: a film that nobody sees is paused, and waits.
document.addEventListener("visibilitychange", show)
setInterval(() => {
    if (!card) return
    if (!answered) frame().contentWindow?.postMessage(JSON.stringify({event: "listening", id: 1}), "*")     // it is deaf until it is ready
    const deaf = answered ? "" : unanswered(Date.now(), begun, trouble)
    if (deaf === "say") { trouble = Deaf; show() }
    else if (deaf === "reload" && !held) { const was = trouble; open(); trouble = kept(was); show() }    // asked again, still said until it answers
    revive()
    if (asked && Date.now() - asked > 10000) { asked = 0; show() }
    if (held && playing && Date.now() - since > 2000) return close()       // it does not pause: then there is none
    if ((playing || held && back) && Date.now() - said > 10000) say("playing")
}, 400)
show()
