// Nina Live's settings page in the car. The page, its cards, their order and their looks are Live's own (live/, not a byte
// changed): this is put in from outside before it begins (ivi-core/web/WebPages.cpp), as Nina Qt does on a desktop
// (nina-qt qml/SettingsWeb.qml). Nothing here touches a card. What it gives:
//   - her transport (/-/nina.js, before this), with the plugins of this car as data in the fields that Live has for its own;
//   - one style: Live's tabs and the cards that only a host has are not shown;
//   - the right dial scrolls the page, and Configure pressed elsewhere leads to the plugin's card, as Live's own does.
"use strict"
;(() => {
const hers = globalThis.__ninaTransport, stream = new EventTarget()
// Live's cards read her state once, as they are made. So who listens late is told that she is there (as nina-stream.js does),
// and the first question waits for her, not for long.
let up = false
const listen = stream.addEventListener.bind(stream)
stream.addEventListener = (kind, heard, how) => {
    listen(kind, heard, how)
    if (kind === "up" && up) queueMicrotask(() => heard(new Event("up")))
}
const there = new Promise(yes => {
    hers.stream().addEventListener("up", yes, {once: true})
    setTimeout(yes, 3000)
})

// What stays is Nina Qt's list, SettingsWeb.qml `cards` and `notHere`, but for Her models: the car has no task runner (ruled
// 25 December 2026). A test compares (tests/node-plugin/same.sh).
const cards = ["nina-plugins-card", "nina-persona-card", "nina-settings-card", "nina-bubble-card"]
const notHere = ["nina-android"]
const style = new CSSStyleSheet()
style.replaceSync(`nav, section.page[data-path=settings] > :is(:not(${cards.join()}, [data-plugin]), ${notHere.map(name => `[data-plugin="${name}"]`).join()})
{ display: none !important; }
html, body { font-family: "Roboto Flex", sans-serif; }`)
document.adoptedStyleSheets = [...document.adoptedStyleSheets, style]

// Live asks for more at once than a plugin's view takes (NodeModel.h, MaxCalls): what is over waits its turn, as in a browser.
let going = 0
const waiting = []
async function ask(...what) {
    if (going >= 4) await new Promise(turn => waiting.push(turn))
    else ++going
    try { return await hers.call(...what) }
    finally { waiting.length ? waiting.shift()() : --going }
}

// Live's branches of the Plugins card, where her own list brings none (its marketplace's words).
const Branches = [
    {name: "persons", title: "Persons", description: "who stands in for her"},
    {name: "skills", title: "Skills", description: "what she knows to do", groups: [{name: "home", title: "Home"}, {name: "office", title: "Office"}]},
    {name: "services", title: "Services", description: "what she reaches outside",
     groups: [{name: "google", title: "Google"}, {name: "messaging", title: "Messaging"}, {name: "information", title: "Information"}]},
    {name: "management", title: "Management", description: "the devices and machines she runs",
     groups: [{name: "devices", title: "Devices"}, {name: "machines", title: "Machines"}]},
]

// What a person can set of a plugin of the car, in the fields of Live's own card for that: her switch for on and off, else text.
const Words = {toggle: () => "", choice: is => is.options.join(", "), number: is => `${is.min} to ${is.max}`, url: () => "", text: () => ""}
const shown = (is, value) => is.kind === "toggle" ? (value ? "on" : "off") : String(value ?? "")
const field = (one, is) => ({
    key: one.key, label: one.unit ? `${one.label} (${one.unit})` : one.label, kind: {url: "url", toggle: "switch"}[is.kind] ?? "text",
    value: shown(is, is.value), default: shown(is, is.default), help: [Words[is.kind](is), one.note].filter(Boolean).join(". "),
})
function meant(is, text) {      // undefined: it is none
    if (is.kind === "toggle") return {on: true, off: false}[text.toLowerCase()]
    if (is.kind === "number") return text !== "" && Number.isFinite(+text) ? +text : undefined
    if (is.kind === "choice") return is.options.find(one => one.toLowerCase() === text.toLowerCase())
    return text
}

let car = [], sets = {}     // IVI Core's plugins, and by name what can be set: {declared, settings}
let told = null             // her settings as she told them last
function market(of) {
    const others = (list, less) => (list || []).filter(one => !less.some(own => own.name === one.name)), settable = Object.entries(sets)
    return {...of, categories: of?.categories?.length ? of.categories : Branches,
        available: [...others(of?.available, car), ...car.map(({name, version, category, about}) => ({name, version, category, description: about, builtin: true}))],
        installed: others(of?.installed, car),
        settings: [...others(of?.settings, car), ...settable.map(([name, {declared, settings}]) =>
            ({name, fields: declared.filter(one => settings[one.key]).map(one => field(one, settings[one.key]))}))]}
}
const joined = settings => ({...settings, plugins: settings.plugins || [], market: market(settings.market)})
const say = () => told && stream.dispatchEvent(new MessageEvent("ev", {data: JSON.stringify({...joined(told), ev: "settings"})}))

async function look() {
    const now = (await ivx.call("plugins").catch(() => ({}))).plugins
    if (!now) return false
    const can = {}
    for (const {name, settings} of now)
        if (settings && name !== "settings") {
            const its = await ivx.call("settings_of", {name}).catch(() => null)
            if (its?.settings) can[name] = {declared: its.declared, settings: its.settings}
            else if (sets[name]) can[name] = sets[name]     // it is away: as it was
        }
    if (JSON.stringify([now, can]) === JSON.stringify([car, sets])) return false
    const before = Object.keys(sets).join()
    car = now
    sets = can
    return {cards: before !== Object.keys(sets).join()}
}
let first = null, asking = 0
// Every card reads her state for itself, as it is made: those that ask while it is on its way have the same answer.
let coming = null
const state = async (...asked) => structuredClone(await (coming ??= read(...asked).finally(() => coming = null)))
async function read(...asked) {
    await there
    await (first ??= look())
    const all = await ask(...asked).catch(error => ({error: String(error), gone: true}))
    clearTimeout(asking)
    if (all.facts?.settings) {
        told = all.facts.settings
        return {...all, facts: {...all.facts, settings: joined(told)}}
    }
    // Just started, she answers before she has her settings: the page is told when they are there, and begins again.
    asking = setTimeout(async () => { if ((await state(...asked).catch(() => null))?.facts?.settings) fresh() }, 1000)
    if (all.gone) throw new Error(all.error)
    return all
}
// She is there again, or something she told was missed: every card is told what is so now.
async function fresh() {
    up = true
    stream.dispatchEvent(new Event("up"))
    const facts = (await state("", "/api/state").catch(() => null))?.facts
    if (facts?.settings)
        for (const [ev, fact] of Object.entries(facts))
            if (fact && typeof fact === "object") stream.dispatchEvent(new MessageEvent("ev", {data: JSON.stringify({...fact, ev})}))
}
async function set(name, values) {
    const {declared, settings} = sets[name], change = {}
    for (const [key, text] of Object.entries(values)) {
        const is = settings[key], label = declared.find(one => one.key === key)?.label
        if (!is || text === shown(is, is.value)) continue
        change[key] = text === "" ? is.default : meant(is, text)
        if (change[key] === undefined) return {error: `${label}: ${Words[is.kind](is)}`}
    }
    if (Object.keys(change).length) {
        const answer = await ivx.call("settings_of", {name, set: change}).catch(() => null)
        if (!answer) return {error: "no answer: nobody knows whether it was set"}
        if (!answer.done) return {error: answer.wrong ? `${declared.find(one => one.key === answer.wrong)?.label ?? answer.wrong}: not taken` : "it could not be kept"}
        await look()
    }
    setTimeout(say)     // after Live's card has this answer
    return {ok: true}
}
globalThis.__ninaTransport = {...hers, stream: () => stream, async call(at, path, body, ...more) {
    if (path === "/api/state") return state(at, path, body, ...more)
    if (path === "/api/do" && body?.action === "plugin_config") {
        const {plugin, values} = JSON.parse(body.arg)
        if (sets[plugin]) return set(plugin, values)
    }
    return ask(at, path, body, ...more)
}}
globalThis.__ninaStreams = {[location.origin]: stream}      // else the page opens one of its own (nina-stream.js)
hers.stream().addEventListener("up", fresh)
hers.stream().addEventListener("down", () => {
    up = false
    stream.dispatchEvent(new Event("down"))
})
for (const kind of ["ev", "status"]) hers.stream().addEventListener(kind, ({data}) => {
    const event = kind === "ev" ? JSON.parse(data) : {}
    if (event.ev !== "settings") return stream.dispatchEvent(new MessageEvent(kind, {data}))
    const {ev, ...settings} = event
    told = {...told, ...settings}
    stream.dispatchEvent(new MessageEvent(kind, {data: JSON.stringify({...event, plugins: event.plugins || [], ...("market" in event ? {market: market(event.market)} : {})})}))
})
// IVI Core says when something of a plugin is another. What a plugin changes and tells nobody is seen within half a minute.
let last = 0, soon = 0
async function again() {
    clearTimeout(soon)
    soon = setTimeout(again, 30000)
    if (document.hidden || !told) return
    last = Date.now()
    const changed = await look()
    if (changed?.cards) location.replace(location.href)     // Live makes a plugin's card as the page begins
    else if (changed) say()
}
again()
const others = () => {
    clearTimeout(soon)
    soon = setTimeout(again, Math.max(100, last + 2000 - Date.now()))     // a plugin that plays may change all the time
}
ivx.addEventListener("others", others)
document.addEventListener("visibilitychange", others)

// The right dial scrolls the page that is on, as a finger does; past its end the dial goes no further.
const page = () => document.querySelector("section.page.on")
const rest = () => {
    const at = page()
    if (at) ivx.look({rest: [+(at.scrollTop > 1), +(at.scrollTop + at.clientHeight < at.scrollHeight - 1)]})
}
ivx.addEventListener("dial", ({detail: {dial, by}}) => {
    if ((dial === "right" || dial === "in") && by) page()?.scrollBy({top: by * 96})
    rest()
})
addEventListener("scroll", rest, {capture: true, passive: true})
ivx.addEventListener("point", ({detail: {name}}) => {
    let tries = 50
    const go = () => {
        const card = document.getElementById(`config-${name}`)
        if (!card) return void (tries-- && setTimeout(go, 100))     // the page is still being made
        card.scrollIntoView({block: "start"})
        card.classList.add("configure")
        setTimeout(() => card.classList.remove("configure"), 1800)
    }
    go()
})

// The waves about her in the bubble's drawing. Live changes three circles' radius for every picture; each time the engine lays the
// drawing out anew, and what that leaves it does not collect by itself, for the script's own memory is small: 65 MiB a minute at 60
// pictures a second, 13 at ten, until WebPages.cpp ends the pages' process at its bound. So the same three circles, of the
// same colour and width, are drawn on a canvas in their place, ten times a second, and not where nobody sees them: nothing is left.
const found = setInterval(() => {
    const plan = document.querySelector("nina-bubble-card")?.shadowRoot?.querySelector("svg.plan"), edge = plan?.querySelector(".edge")
    if (!edge) return
    clearInterval(found)
    const waves = [...plan.querySelectorAll(".ripple")], {stroke, strokeWidth} = getComputedStyle(waves[0])
    const {width, height} = plan.querySelector(".wall").getBBox(), [x, y] = ["cx", "cy"].map(at => +edge.getAttribute(at))
    waves.forEach(wave => {
        wave.replaceChildren()      // Live's <animate>
        wave.style.display = "none"
    })
    const place = document.createElementNS("http://www.w3.org/2000/svg", "foreignObject"), canvas = document.createElement("canvas"), pen = canvas.getContext("2d")
    canvas.style.display = "block"
    place.append(canvas)
    edge.before(place)
    // In the screen's pixels: a canvas of 3.5 units of the drawing would be rounded to 4.
    new ResizeObserver(() => {
        const px = plan.getScreenCTM()?.a
        if (!px) return
        place.setAttribute("width", canvas.width = Math.ceil(width * px))
        place.setAttribute("height", canvas.height = Math.ceil(height * px))
        place.setAttribute("transform", `scale(${1 / px})`)
        pen.scale(px, px)
        pen.strokeStyle = stroke
        pen.lineWidth = parseFloat(strokeWidth)
    }).observe(plan)
    let seen = false
    new IntersectionObserver(([now]) => seen = now.isIntersecting).observe(plan)
    setInterval(() => {
        if (!seen || document.hidden) return
        pen.clearRect(0, 0, width, height)
        waves.forEach((_, n) => {
            const gone = (performance.now() / 1000 + 3 - n) / 3 % 1
            pen.globalAlpha = .9 * (1 - gone)
            pen.beginPath()
            pen.arc(x, y, edge.getAttribute("r") * gone, 0, 2 * Math.PI)
            pen.stroke()
        })
    }, 100)
}, 200)
})()
