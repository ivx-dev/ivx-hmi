// The weather's page. Whole, it is Nina Live's weather card (live/, NOTICE), which gets its forecast from this car's plugin and
// not from her panel. On Home it is one line in the Frame's head, as Live's.
const get = id => document.getElementById(id)
const full = ivx.kind === "full"

const degrees = value => Math.round(value) + " °C"
const wet = step => step.rain > 0 ? step.rain.toFixed(1) + " mm" : ""
const words = (list, by) => list.filter(s => s).join(by)

const ready = () => ivx.state.phase === "ready"
const now = () => ivx.state.celsius === undefined ? "No forecast for now" : words([degrees(ivx.state.celsius), ivx.state.words], ", ")
function trouble() {     // why there is no forecast
    const s = ivx.state
    return ({
        notSetUp: "The weather service is not set up in this car",
        noPlace: "The car does not know where it is",
        loading: "Asking for the forecast…",
        unreachable: s.link === "refused" ? "The weather service refuses to answer" : "The weather service does not answer",
    })[s.phase] ?? ""
}

// A question to the plugin that is asked again until it is answered; only the newest counts.
function asking(operation, take) {
    let mine = 0
    return async function ask() {
        const at = ++mine
        try {
            const answer = await ivx.call(operation)
            if (at === mine) take(answer)
        } catch {
            if (at === mine) setTimeout(() => at === mine && ivx.available && ask(), 2000)
        }
    }
}

// Home: now and today, in one line.
let today = null
const askAhead = asking("ahead", answer => { today = answer.days?.[0]; show() })
const sentence = () => (ivx.state.invented ? "Stand-in: " : "") + words([now(),
    today && words([`today ${Math.round(today.low)} to ${degrees(today.high)}`, wet(today)], ", ")], "; ")

// Live's card asks its panel for a series, and hears the answer as an event of the panel's.
const panel = new EventTarget()
const tell = series => panel.dispatchEvent(new MessageEvent("ev", {data: JSON.stringify({ev: "weather_series", ...series})}))
const askSeries = asking("series", series => { if (series.hours?.length) tell(series) })
globalThis.__ninaTransport = {
    stream: () => panel,
    call: async (_, path, body) => {
        if (path !== "/api/do" || body?.action !== "weather_series") return {error: "not in this car"}
        askSeries()
        return {ok: true}
    },
    socket: () => { throw new Error("no sound here") },
}

// Live's card is as high as it likes, for a screen that stands upright; the car's is low. So the graphs get what the line on top and
// the days leave, but never less than their labels need, nor more than Live's.
const Live = {PA: 156, PB: 116, PC: 76}, Least = {PA: 66, PB: 60, PC: 24}, Rest = 34 + 74 + 3 * 6 + 14 + 2
const low = () => innerHeight < Rest + 150 + 8     // a bench with a mouse has arrows under the card: what is between the graphs gives way, not their last line
function heights() {
    const all = of => of.PA + of.PB + of.PC, share = Math.min(1, Math.max(0, (innerHeight - Rest - all(Least)) / (all(Live) - all(Least))))
    return {GAP: low() ? 5 : 6, ...Object.fromEntries(Object.keys(Live).map(k => [k, Math.round(Least[k] + share * (Live[k] - Least[k]))]))}
}

let card = null    // Live's, while there is a forecast
// Live's card in the car's palettes, day and night (live-look.js), once it is there
const dressed = () => Promise.all([import("./live-look.js"), import("./live/nina-ui.js")]).then(([{dress}, {sheet}]) => dress(sheet))
addEventListener("resize", () => {
    if (!card?.data) return
    card.c.heights = heights()
    card.draw()
})
async function graph() {
    if (ready()) await import("./live/nina-weather.js").then(dressed)
    if (!ready()) {
        card = null
        get("live").replaceChildren()
    } else if (!card) {
        card = document.createElement("nina-weather-card")
        card.setConfig({panel: "car", heights: heights()})
        // Live's graph takes a finger sideways alone; on this low screen it is most of what a finger finds.
        // And its first line is one row high; at its end is the way back, and what the forecast is not.
        const both = new CSSStyleSheet()
        both.replaceSync(`.scroll { touch-action: pan-x pan-y !important } .now { height: 34px; box-sizing: border-box; padding: 0 270px 0 10px; gap: 10px }
            .now .ic svg { display: block; width: 34px; height: 34px } .now .big { font-size: 30px; line-height: 1 }
            .now .what { white-space: nowrap; overflow: hidden } .now .what :is(b, span) { overflow: hidden; text-overflow: ellipsis } .now .what b { font-size: 14px; line-height: 17px } .now .what span { display: block; line-height: 16px }
            @media (max-height: 299px) { .now { height: 30px } .now .ic svg { width: 30px; height: 30px } .now .big { font-size: 26px } .now .what b { line-height: 16px } .now .what span { line-height: 14px } }
            @media (max-width: 600px) { .now { padding-right: 56px } .now .big { width: 62px } :host([marked]) .now .what span { visibility: hidden } }`)
        card.shadowRoot.adoptedStyleSheets = [...card.shadowRoot.adoptedStyleSheets, both]
        // Live's writes its labels anew at each step of a finger; here only when the finger is at another hour, for the engine
        // keeps what is thrown away (2 MiB a drag) until this page is ended for it.
        const point = card.point
        let stands = []
        card.point = (hour, x, line) => {
            const now = [hour, line, card.root.querySelector(".scroll").scrollLeft]     // its labels keep in sight as it is scrolled
            if (now.every((what, i) => what === stands[i])) return
            stands = now
            point.call(card, hour, x, line)
        }
        mark()
        get("live").replaceChildren(card)       // it asks by itself
    } else {
        askSeries()
    }
}

function show() {
    const {invented, standIn} = ivx.state
    if (!full) return ivx.look({line: ready() ? sentence() : trouble(), standIn: ready() && invented === true})
    ivx.look({line: trouble()})      // the forecast is the card's to say
    get("caution").textContent = ready() && invented ? "Stand-in: not a real forecast" : standIn ? "Stand-in: not the car's place" : ""
    get("caution").hidden = !get("caution").textContent
    mark()
}
const mark = () => card?.toggleAttribute("marked", !get("caution").hidden)     // on a narrow page the caution has a line of the card's
document.querySelector("main").hidden = !full

ivx.addEventListener("state", () => {
    show()
    if (full) graph()
    else if (ready() && ivx.available) askAhead()
})
