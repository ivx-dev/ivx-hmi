// The weather's page. Whole, it is Nina Live's weather card (live/, NOTICE), which gets its forecast from this car's plugin and
// not from her panel, and the person's yes to asking for one. On Home it is one line in the Frame's head, as Live's.
const get = id => document.getElementById(id)
const full = ivx.kind === "full"

const degrees = value => Math.round(value) + " °C"
const wet = step => step.rain > 0 ? step.rain.toFixed(1) + " mm" : ""
const dayName = (day, at) => at ? new Date(day.year, day.month - 1, day.day).toLocaleDateString([], {weekday: "short"}) : "today"
const words = (list, by) => list.filter(s => s).join(by)

const ready = () => ivx.state.phase === "ready"
const now = () => ivx.state.celsius === undefined ? "No forecast for now" : words([degrees(ivx.state.celsius), ivx.state.words], ", ")
function line() {
    const s = ivx.state
    return ({
        notSetUp: "The weather service is not set up in this car",
        off: full ? "Off" : "Off. Open it to allow the car's area to be sent.",
        noPlace: "The car does not know where it is",
        loading: "Asking for the forecast…",
        ready: s.low === undefined ? "" : `Today ${Math.round(s.low)} to ${degrees(s.high)}`,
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

// Home: now; today and the next two days.
let ahead = []
const askAhead = asking("ahead", answer => { ahead = answer.days ?? []; show() })
const sentence = () => (ivx.state.invented ? "Stand-in: " : "") + words([now(), ahead.slice(0, 3).map((d, i) =>
    words([dayName(d, i), d.words, `${Math.round(d.low)}/${Math.round(d.high)} °C`, wet(d)], " ")).join(", ")], "; ")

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
        get("live").replaceChildren(card)       // it asks by itself
    } else {
        askSeries()
    }
}

let sending = false
async function allow(yes) {
    sending = true
    get("trouble").textContent = ""
    show()
    try {
        const {done} = await ivx.call("settings_set", {send_area: yes})
        if (!done) get("trouble").textContent = "It could not be kept."
    } catch {
        get("trouble").textContent = "No answer: nobody knows whether it was set."
    }
    sending = false
    show()
}

function show() {
    const {phase, invented, standIn} = ivx.state
    if (!full) return ivx.look({line: ready() ? sentence() : line(), standIn: ready() && invented === true})
    ivx.look({line: line()})
    get("caution").textContent = ready() && invented ? "Stand-in: not a real forecast" : standIn ? "Stand-in: not the car's place" : ""
    for (const id of ["caution", "trouble"]) get(id).hidden = !get(id).textContent
    get("question").hidden = get("allow").hidden = phase !== "off"
    get("forget").hidden = !phase || phase === "off"
    get("allow").disabled = get("forget").disabled = sending || !ivx.available
}
get("allow").onclick = () => allow(true)
get("forget").onclick = () => allow(false)
document.querySelector("main").hidden = !full

ivx.addEventListener("state", () => {
    show()
    if (full) graph()
    else if (ready() && ivx.available) askAhead()
})
