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

const main = document.querySelector("main")
const films = await (await fetch("films.json")).json()
const chosen = !ivx.named ? null : films.playlist ? {playlist: films.playlist} : films.video ? {video: films.video} : null

let card = null, playing = false, said = 0, done = ivx.state.number ?? null, answered = false, begun = 0, trouble = ""
let back = false     // it was playing when its pane was folded away or the car moved: it goes on when that is over
let moved = 0        // since when the car is not known to be parked, with a film there
const frame = () => card.shadowRoot.querySelector("iframe")
const say = what => { said = Date.now(); ivx.call(what).catch(() => {}) }   // "stop" comes when nobody answers it

// The film is as large as its shape allows: over one row with its buttons, or on a wide place in the middle, and they stand at its
// right. In the small pane (356 wide) it is at the top, and they are larger. Nothing lies on it; the Frame's cross is in the corner of the row, or beside the film.
const Row = 40, Aside = 64
const ours = new CSSStyleSheet()
ours.replaceSync(`ha-card { background: #0d0a09 !important; border: 0 !important; border-radius: 0 !important }
    iframe { inset: auto !important; left: var(--x) !important; top: var(--y) !important; width: var(--w) !important; height: var(--t) !important }
    .ctl { top: auto; height: ${Row}px !important; background: none !important } .ctl button { height: ${Row - 4}px !important; line-height: ${Row - 4}px !important }
    :host([small]) .ctl { top: var(--t) !important; bottom: auto; height: 64px !important }
    :host([small]) .ctl button { width: 56px; height: 48px !important; line-height: 48px !important }
    :host([beside]) .ctl { left: calc(var(--x) + var(--w)) !important; top: 0; height: auto !important; flex-direction: column }
    :host([beside]) .ctl button { width: 48px; height: 44px !important; line-height: 44px !important }`)
function fit() {
    if (!card) return
    const under = Math.min(innerWidth * 9 / 16, innerHeight - Row), beside = Math.min(innerHeight, (innerWidth - 2 * Aside) * 9 / 16)
    const aside = beside > under, high = Math.round(aside ? beside : under), wide = Math.min(innerWidth, Math.round(high * 16 / 9))
    const small = !aside && innerWidth < 400
    card.toggleAttribute("beside", aside)
    card.toggleAttribute("small", small)
    const at = {x: (innerWidth - wide) / 2, y: small ? 0 : (innerHeight - (aside ? 0 : Row) - high) / 2, w: wide, t: high}
    for (const [name, px] of Object.entries(at)) card.style.setProperty("--" + name, px + "px")
}
addEventListener("resize", fit)

function open() {
    card = document.createElement("nina-video-card")
    card.setConfig({...chosen, autoplay: false, mute: false, height: "100%"})
    card.shadowRoot.adoptedStyleSheets = [...card.shadowRoot.adoptedStyleSheets, ours]
    fit()
    main.replaceChildren(card)
    playing = answered = false
    begun = Date.now()
    trouble = ""
}
function close() {
    card = null
    back = false
    moved = 0
    main.replaceChildren()
    if (playing) say("closed")
    playing = false
}
// It is paused, and goes on by itself or not.
function hold(goes) {
    if (playing) card.cmd("pauseVideo")
    back = goes && (playing || back)
}
function goOn() {
    if (!card || !back || document.hidden || !ivx.typing) return
    back = false
    card.cmd("playVideo")
}
function show() {
    const may = chosen && ivx.available
    if (may && ivx.typing && !card) open()
    if (!may && card) close()
    if (card && !ivx.typing !== !!moved) {
        moved = ivx.typing ? 0 : Date.now()
        card.style.visibility = moved ? "hidden" : ""       // at once: the player need not answer for it
        moved ? hold(!document.hidden || ivx.folded) : goOn()
    }
    ivx.look({line: !chosen ? "No film is set up in this car" : !ivx.typing ? "Films are shown while the car is parked" : trouble})
}

addEventListener("message", event => setTimeout(() => {     // after the card's own, which keeps `playing`: it listens later than this
    if (!card || event.source !== frame().contentWindow) return
    let told
    try { told = JSON.parse(event.data) } catch { return }
    answered = true
    if (told.event === "onError") trouble = "YouTube does not play this film here"
    else if (card.playing) trouble = ""
    if (card.playing !== playing) say((playing = card.playing) ? "playing" : "paused")
    show()
}))
ivx.addEventListener("state", () => {
    show()
    const {order, number} = ivx.state
    if (done === null || !number) return void (done = number ?? null)       // an order from before this page is nobody's
    if (number === done) return
    done = number
    if (!card) return
    if (order === "play" && (document.hidden || moved)) {      // what had interrupted it is over, and nobody sees it
        back = !document.hidden || ivx.folded
        return say("paused")
    }
    card.cmd(order === "play" ? "playVideo" : "pauseVideo")
})
// A panel that is left, or folded away, is hidden and not closed: a film that nobody sees is paused.
document.addEventListener("visibilitychange", () => {
    if (!card) return
    document.hidden ? hold(ivx.folded) : goOn()
})
setInterval(() => {
    if (!card) return
    if (!answered) frame().contentWindow?.postMessage(JSON.stringify({event: "listening", id: 1}), "*")     // it is deaf until it is ready
    if (!answered && !trouble && Date.now() - begun > 15000) { trouble = "YouTube does not answer"; show() }
    if (moved && playing && Date.now() - moved > 2000) return close()       // it does not pause: then there is none
    if (playing && Date.now() - said > 10000) say("playing")
}, 400)
show()
