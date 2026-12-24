// Nina's settings: the cards of Nina Live's settings page (live/, NOTICE), over her node in the car (/-/nina.js).
const Cards = ["nina-settings-card"]

const main = document.querySelector("main")
async function draw() {
    await import("./live/nina-cards.js")
    main.replaceChildren(...Cards.map(name => {
        const card = document.createElement(name)
        card.setConfig({})
        return card
    }))
}
// A card reads her state once, when it is made; so they are made when she is there, and again when something was missed.
globalThis.__ninaTransport.stream().addEventListener("up", draw)
ivx.addEventListener("state", () => ivx.look({line: ivx.available ? "" : "Nina is away"}))
