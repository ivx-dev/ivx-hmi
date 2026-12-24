// Nina's settings: the cards of Nina Live's settings page (live/, NOTICE), over her node in the car (/-/nina.js).
// Each with the part of her state that it is drawn from: a card whose part she does not send is not there.
const Cards = {"nina-persona-card": "personas", "nina-settings-card": "settings"}
// Rows of Live's settings card that her node in the car does not answer yet: her look, the greeting, her temperament.
const NotYet = [".persona", ".greetw", ".w0", ".w1", ".w2", ".ms", ".adv", ".save"]

const main = document.querySelector("main")
let drawn = 0
async function draw() {
    const mine = ++drawn
    await import("./live/nina-icons.js")
    await import("./live/nina-cards.js")
    const state = await globalThis.__ninaTransport.call("", "/api/state").catch(() => null)
    if (mine !== drawn) return
    // Just started, she answers before she has her settings: then again, until there is a card.
    const there = Object.keys(Cards).filter(name => state?.facts?.[Cards[name]])
    if (!there.length) return void setTimeout(() => mine === drawn && ivx.available && draw(), 1000)
    main.replaceChildren(...there.map(name => {
        const card = document.createElement(name)
        card.setConfig({})
        if (name === "nina-settings-card") {
            const at = card.shadowRoot
            for (const not of [...NotYet.map(one => at.querySelector(one).closest(".row")), at.querySelector(".content > .note:last-child")])
                not?.style.setProperty("display", "none")
            at.querySelector(".sub").textContent = "when she keeps quiet"
        }
        return card
    }))
}
// A card reads her state once, when it is made; so they are made when she is there, and again when something was missed.
globalThis.__ninaTransport.stream().addEventListener("up", draw)
// Live opens a card large by its icon; here the page is as high as its cards, and nothing is larger.
main.addEventListener("click", event => {
    if (event.composedPath().some(at => at.classList?.contains("icon"))) event.stopImmediatePropagation()
}, true)
