// Nina's calendar: Nina Live's own card (live/, NOTICE) over her node in the car (/-/nina.js): a week, a month, the coming weeks.
const hers = globalThis.__ninaTransport
// The card waits for the event with its days and does not look at the answer: a "no" of hers has to fail, or it waits for ever.
globalThis.__ninaTransport = {...hers, async call(...what) {
    const answer = await hers.call(...what)
    if (answer?.error) throw new Error(answer.error)
    return answer
}}
// The card keeps which view was chosen in the browser's storage, and a page in the car has none: here for as long as the page lives.
const kept = new Map()
Object.defineProperty(globalThis, "localStorage", {value: {getItem: name => kept.get(name) ?? null, setItem: (name, what) => kept.set(name, String(what))}})
await import("./live/nina-icons.js")
await import("./live/nina-panels.js")

const card = document.createElement("nina-calendar-card")
card.setConfig({})
const ours = new CSSStyleSheet()    // its head and picture are the Frame's, it fills the panel, and + is typing: for a parked car
ours.replaceSync(`ha-card { padding: 0; background: none } .bg, .head { display: none !important } .content { margin: 0 }
    ha-card * { text-shadow: none } .gc { height: 100vh } .gc-nav { width: 44px; height: 44px } .gc-today, .gc-mode select { height: 44px }
    :host(:not([parked])) .gc-add, :host(:not([parked])) .gc-form { display: none }`)
card.shadowRoot.adoptedStyleSheets = [...card.shadowRoot.adoptedStyleSheets, ours]

function show() {
    if (!ivx.typing && card.hasAttribute("parked") && card.shadowRoot.querySelector(".gc-form")) card.pop("")
    card.toggleAttribute("parked", ivx.typing)
}
ivx.addEventListener("state", show)
show()
hers.stream().addEventListener("ev", event => {
    const told = JSON.parse(event.data)
    if (told.ev === "calendar" && told.calendar) ivx.look({line: told.calendar})
})
hers.stream().addEventListener("up", () => card.read())    // she is there, or something of hers was missed
document.querySelector("main").append(card)
