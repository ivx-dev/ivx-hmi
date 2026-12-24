// Films of YouTube's in Nina Live's video card (live/, NOTICE), whose player is YouTube's own, in a frame. What is shown is in
// films.json. A film is a picture that moves: there is one only while the car is known to be parked. Its sound has a turn, as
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
let back = false     // it was playing when its pane was folded away: it goes on when that is back
const frame = () => card.shadowRoot.querySelector("iframe")
const say = what => { said = Date.now(); ivx.call(what).catch(() => {}) }   // "stop" comes when nobody answers it

function open() {
    card = document.createElement("nina-video-card")
    card.setConfig({...chosen, autoplay: false, mute: false, height: "100%"})
    main.replaceChildren(card)
    playing = answered = false
    begun = Date.now()
    trouble = ""
}
function close() {
    card = null
    back = false
    main.replaceChildren()
    if (playing) say("closed")
    playing = false
}
function show() {
    const may = chosen && ivx.typing && ivx.available
    if (may && !card) open()
    if (!may && card) close()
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
    if (order === "play" && document.hidden) {      // what had interrupted it is over, and nobody sees it
        back = ivx.folded
        return say("paused")
    }
    card.cmd(order === "play" ? "playVideo" : "pauseVideo")
})
// A panel that is left, or folded away, is hidden and not closed: a film that nobody sees is paused.
document.addEventListener("visibilitychange", () => {
    if (!card) return
    if (document.hidden && playing) {
        back = ivx.folded
        card.cmd("pauseVideo")
    } else if (!document.hidden && back) {
        back = false
        card.cmd("playVideo")
    }
})
setInterval(() => {
    if (!card) return
    if (!answered) frame().contentWindow?.postMessage(JSON.stringify({event: "listening", id: 1}), "*")     // it is deaf until it is ready
    if (!answered && !trouble && Date.now() - begun > 15000) { trouble = "YouTube does not answer"; show() }
    if (playing && Date.now() - said > 10000) say("playing")
}, 400)
show()
