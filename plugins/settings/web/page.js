// Nina's settings: the cards of Nina Live's settings page (live/, NOTICE) in its order, over her node in the car (/-/nina.js).
// Her state says what there is: a card is here when she sends the part it is drawn from (`from`), and a piece of it when
// she does what it asks for: `does`, the names of the actions and preferences that she takes in this car. So this page
// needs no change when she learns one. `needs`: what a card is nothing without; `parts`: a piece of it, and its action.
const Cards = [
    {tag: "nina-plugins-card", from: s => s.facts?.settings?.market, needs: [], parts: {
        ".plugsw": "plugin_enable", ".pl button, .pl select": "plugin_install", ".mk button": "plugin_market_remove",
        ".add, .add + .note": "plugin_market_add", ".refresh": "plugin_market_update"}},
    {tag: "nina-persona-card", from: s => s.facts?.personas, needs: ["persona"], icon: "mdi:account-multiple", parts: {
        ".row:has(.pvoice)": "persona_voice", ".row:has(.hold)": "persona_hold", ".attire-row": "persona_attire"}},
    {tag: "nina-settings-card", from: s => s.facts?.settings, needs: [], parts: {
        ".row:has(.persona)": "look", ".wake": "wake_word", ".noisef": "noise_filter", ".row:has(.dndw)": "dnd",
        ".dndspans, .row:has(.dndadd)": "dnd_spans", ".row:has(.greetw)": "greet",
        ".row:has(input[type=range]), .reset, .content > .note:last-child": "temperament"}},
    // Her voice in a car, and not the music: the car's sound is its own.
    {tag: "nina-bubble-card", from: s => s.prefs?.bubble, needs: ["bubble"], config: {room: 2.5}, parts: {
        ".minus": "quieter", ".plus": "louder", ".hear": "sample", ".row:has(.d)": "bubble_here", ".reset": "bubble_reset"},
        words: {".sub": "how far her voice carries", ".content > .note:last-child": "Drag the bubble's edge, or − and +: her voice carries to it. To calibrate, size it until she is comfortable where you sit, then Save. The music has the volume in the bar."},
        style: ".plan { width: auto !important; height: 190px; margin: 0 auto; }"},     // beside it the page is dragged,
    {tag: "nina-models-card", from: s => s.facts?.settings, needs: [], parts: {     // without a task runner it says that there is none
        ".where, .lm, .save, .content > .note:last-child": "task_models",
        ".refresh": "task_models_refresh", ".think": "task_thinking"}},
]
const Before = ["dnd", "dnd_spans", "wake_word", "noise_filter"]     // of a Nina that does not say it yet

const main = document.querySelector("main"), panel = globalThis.__ninaTransport
// The bubble's card asks each five seconds who stands where. A car has no radar.
const call = panel.call
panel.call = (at, path, ...more) => path === "/api/recent" ? Promise.resolve([]) : call(at, path, ...more)

let drawn = 0
function made({tag, config, parts, words, icon, style: own = ""}, does) {
    const card = document.createElement(tag)
    card.setConfig(config || {})
    const at = card.shadowRoot, not = Object.keys(parts).filter(part => !does.includes(parts[part]))
    if (tag === "nina-settings-card") {
        if (!does.includes("look") && !does.includes("temperament")) not.push(".save")
        if (!does.includes("look")) words = {".sub": "when she keeps quiet"}
        else if (!does.includes("temperament")) words = {".sub": "her look, and when she keeps quiet"}
    }
    for (const [part, said] of Object.entries(words || {})) at.querySelector(part).textContent = said
    if (icon) at.querySelector(".icon ha-icon").setAttribute("icon", icon)     // Live's own is not in its drawings
    const style = document.createElement("style")
    style.textContent = own + not.map(part => `:is(${part}) { display: none !important; }`).join("\n")
    at.append(style)
    return card
}
async function draw() {
    const mine = ++drawn
    await import("./live/nina-icons.js")
    await import("./live/nina-cards.js")
    const state = await panel.call("", "/api/state").catch(() => null)
    if (mine !== drawn) return
    const does = Array.isArray(state?.does) ? state.does : Before
    const there = state?.facts?.settings ? Cards.filter(({from, needs}) => from(state) && needs.every(one => does.includes(one))) : []
    // Just started, she answers before she has her settings: then again, until all that she has is there.
    if (!there.length) return void setTimeout(() => mine === drawn && ivx.available && draw(), 1000)
    main.replaceChildren(...there.map(card => made(card, does)))
}
// A card reads her state once, when it is made; so they are made when she is there, and again when something was missed.
panel.stream().addEventListener("up", draw)
// Live opens a card large by its icon; here the page is as high as its cards, and nothing is larger.
main.addEventListener("click", event => {
    if (event.composedPath().some(at => at.classList?.contains("icon"))) event.stopImmediatePropagation()
}, true)
