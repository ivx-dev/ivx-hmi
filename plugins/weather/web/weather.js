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

let card = null    // Live's, while there is a forecast
async function graph() {
    if (ready()) await import("./live/nina-weather.js")
    if (!ready()) {
        card = null
        get("live").replaceChildren()
    } else if (!card) {
        card = document.createElement("nina-weather-card")
        card.setConfig({panel: "car"})
        // Live's graph takes a finger sideways alone; on this low screen it is most of what a finger finds.
        const both = new CSSStyleSheet()
        both.replaceSync(".scroll { touch-action: pan-x pan-y !important }")
        card.shadowRoot.adoptedStyleSheets = [...card.shadowRoot.adoptedStyleSheets, both]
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
}
document.querySelector("main").hidden = !full

ivx.addEventListener("state", () => {
    show()
    if (full) graph()
    else if (ready() && ivx.available) askAhead()
})
