// Nina's settings: the cards of Nina Live's settings page (live/, NOTICE), over her node in the car (/-/nina.js).
// Each with the part of her state that it is drawn from: a card whose part she does not send is not there.
const Cards = {"nina-persona-card": "personas", "nina-settings-card": "settings"}
const NotYet = [".greetw"]      // of the settings card: her greeting was not tried in a car

const main = document.querySelector("main")
let drawn = 0
async function draw() {
    const mine = ++drawn
    await import("./live/nina-icons.js")
    await import("./live/nina-cards.js")
    const state = await globalThis.__ninaTransport.call("", "/api/state").catch(() => null)
    if (mine !== drawn) return
    if (!state?.facts) return setTimeout(() => mine === drawn && ivx.available && draw(), 2000)
    main.replaceChildren(...Object.keys(Cards).filter(name => state.facts[Cards[name]]).map(name => {
        const card = document.createElement(name)
        card.setConfig({})
        for (const not of NotYet) card.shadowRoot?.querySelector(not)?.closest(".row")?.style.setProperty("display", "none")
        return card
    }))
}
// A card reads her state once, when it is made; so they are made when she is there, and again when something was missed.
globalThis.__ninaTransport.stream().addEventListener("up", draw)
// Live opens a card large by its icon; here the page is as high as its cards, and nothing is larger.
main.addEventListener("click", event => {
    if (event.composedPath().some(at => at.classList?.contains("icon"))) event.stopImmediatePropagation()
}, true)
