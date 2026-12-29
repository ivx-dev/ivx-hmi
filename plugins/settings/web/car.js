// Nina Live's settings page in the car. The page, its cards, their order and their looks are Live's own (live/, not a byte
// changed): this is put in from outside before it begins (ivi-core/web/WebPages.cpp), as Nina Qt does on a desktop
// (nina-qt qml/SettingsWeb.qml). Nothing here touches a card. What it gives:
//   - her transport (/-/nina.js, before this), with the plugins of this car as data in the fields that Live has for its own;
//   - one style: Live's tabs and the cards that only a host has are not shown, and the Plugins card's list is not a box that
//     scrolls inside the page that scrolls (it hid its last rows with no sign: a test guest, 26 December 2026); the page at
//     half its size, and her sound bubble whole on it;
//   - the right dial scrolls the page, and Configure pressed elsewhere leads to the plugin's card, as Live's own does;
//   - the cards in three groups, one at a time, as the top bar's Settings menu says (ivx.view): Nina, Plugins, System;
//   - Live's cards in the car's two palettes, day and night: live-look.js, rules added to Live's own sheet in the car's variables;
//   - two cards of the car's own after Live's: ivx-appearance-card, Auto, Light or Dark, kept by Nina; and ivx-software-card, the
//     car's software and its update, asked of Nina.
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
style.replaceSync(`nav, section.page[data-path=settings] > :is(:not(${cards.join()}, [data-plugin], ivx-appearance-card, ivx-software-card), ${notHere.map(name => `[data-plugin="${name}"]`).join()})
{ display: none !important; }
html, body { font-family: "Roboto Flex", sans-serif; }
html, body { background: var(--ivx-bg) !important; color: var(--ivx-text) !important; }   /* her page's ground is the car's, day and night */
nina-plugins-card { --list-height: none; }
section.page[data-path=settings] { zoom: .5; }   /* the whole page at half its size (the owner, 28 December 2026) */`)
// The settings in three groups (the owner, 29 December 2026): Nina has all about the person and the setup, Google's settings
// with it; System is the car's own: day and night, its software; Plugins is the rest, a plugin of tomorrow too. A page that is told of no
// group shows all.
const Hers = ["google", "nina-google"]
const Groups = {
    nina: ["nina-persona-card", "nina-settings-card", "nina-bubble-card", ...Hers.map(name => `[data-plugin="${name}"]`)],
    system: ["ivx-appearance-card", "ivx-software-card"],
}
const inGroup = {
    nina: `:not(${Groups.nina.join()})`,
    system: `:not(${Groups.system.join()})`,
    plugins: `:is(${[...Groups.nina, ...Groups.system].join()})`,
}
for (const [group, others] of Object.entries(inGroup))
    style.insertRule(`:root[data-group=${group}] section.page[data-path=settings] > ${others} { display: none !important; }`, style.cssRules.length)
document.adoptedStyleSheets = [...document.adoptedStyleSheets, style]
const ofPlugin = name => Hers.includes(name) ? "nina" : "plugins"
let wanted = ""     // the group asked for (a plugin's Configure), until the bar has it
function group() {
    if (wanted && ivx.view === wanted) ivx.look({view: wanted = ""})
    const root = document.documentElement, now = inGroup[ivx.view] ? ivx.view : ""
    if (!root || (root.dataset.group ?? "") === now) return
    if (now) root.dataset.group = now
    else delete root.dataset.group
    const at = page()
    if (at) at.scrollTop = 0        // another group begins at its top
    rest()
}
ivx.addEventListener("state", group)
// The zoom is the settings page's, not the root's: what is put over the page from outside (ivx.js's list of a <select>) is
// placed in the screen's pixels, which a zoomed root would halve. Live's sound bubble is as wide as its card, and its height
// follows: 1236 by 880 pixels on the car's screen of 1280 by 340, where the page shows 320 of its height; it was never seen
// whole (the owner: "not possible to see it at all"). The page's half size does not make it smaller: it is still its card's
// width. So it is at most 640 of the page's pixels wide (320 on the screen, 228 high), or 45% of its card where that is less
// (half of what it was, with the card's padding halved too), in the middle. Live's card sets no limit of a width, so this
// rule is added to her sheet, which each card adopts first.
const Bubble = ":host(nina-bubble-card) .plan { max-width: min(45%, 640px); margin: 0 auto; }"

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
let shop = {}, asked = 0    // the car's marketplace, and when it was asked; not there: its plugins are as built in
let wrong = ""              // why the last change was refused, which the card has as the answer: told as news too it would go after a while
let told = null             // her settings as she told them last
// What the car has and what it can have, in the fields that Live's card reads. One that belongs to the car is "shipped": updated, never removed. And
// "builtin", which Live's row does not say of a shipped one: without it the branch's "4 of 5 in use" leaves it out.
const Shop = "ivx"
const later = (a, b) => a.localeCompare(b, "en", {numeric: true}) > 0
const Doing = {install: name => `installing ${name}…`, remove: name => `uninstalling ${name}…`, refresh: () => "checking the marketplaces…"}
// What a person's change of one plugin is doing, and what came of it, in that plugin's own row: Live says it only beside Check
// again, a screen below the row that was pressed (a test guest, 26 December 2026; revisor's decision, s-854bd641). While the
// marketplace is at it, and as long as it tells its last (two minutes, market/README.md): "Installed", "Removed", or why not.
const Came = {install: "Installed", remove: "Removed"}
function noted(name) {
    if (!shop.there) return ""
    if (shop.doing?.name === name) return Doing[shop.doing.what]?.(name) ?? ""
    const last = shop.last
    if (last?.name !== name || !Came[last.what]) return ""
    return last.done ? Came[last.what] : last.said || ""
}
const about = (text, name) => [text, noted(name)].filter(Boolean).join(" · ")
function rows() {
    if (!shop.there) return {available: car.map(({name, version, category, about}) => ({name, version, category, description: about, builtin: true})), installed: []}
    const newest = ({name, version}) => (offer => offer && shop.valid && later(offer.version, version) ? offer.version : version)(shop.offers.find(one => one.name === name))
    return {available: [
        ...car.map(one => ({name: one.name, version: newest(one), category: one.category, description: about(one.about, one.name), marketplace: Shop,
            ...(one.removable ? {installed: true} : {builtin: true, shipped: true, shipped_version: one.version})})),
        ...shop.offers.filter(offer => shop.valid && !car.some(one => one.name === offer.name))
            .map(offer => ({name: offer.name, version: offer.version, category: offer.category, description: about(offer.about, offer.name), marketplace: Shop}))],
        installed: car.filter(one => one.removable).map(one => ({name: one.name, marketplace: Shop, version: one.version,
            state: one.state !== "ready" ? one.state : "", error: one.why}))}    // Live's row has Restart for one with a state: not for one that runs well
}
function market(of) {
    const {available, installed} = rows(), others = (list, less) => (list || []).filter(one => !less.some(own => own.name === one.name)), settable = Object.entries(sets)
    const doing = shop.there && Doing[shop.doing.what]?.(shop.doing.name)
    return {...of, categories: of?.categories?.length ? of.categories : Branches,
        available: [...others(of?.available, available), ...available], installed: [...others(of?.installed, available), ...installed],
        ...(shop.there ? {last: doing || shop.last.said !== wrong && shop.last.said || of?.last,
            marketplaces: [{name: Shop, from: "for this car", official: true}, ...(shop.source?.server ? [{name: shop.source.server, from: Second}] : []), ...(of?.marketplaces || [])]} : {}),
        settings: [...others(of?.settings, car), ...settable.map(([name, {declared, settings}]) =>
            ({name, fields: declared.filter(one => settings[one.key]).map(one => field(one, settings[one.key]))}))]}
}
const joined = settings => ({...settings, plugins: settings.plugins || [], market: market(settings.market)})
const say = () => told && stream.dispatchEvent(new MessageEvent("ev", {data: JSON.stringify({...joined(told), ev: "settings"})}))

// The marketplace is asked now and then, and while it is at work: each question starts a program there.
async function visit() {
    asked = Date.now()
    shop = await ivx.call("market").catch(() => null) ?? shop
}
async function look(anew) {
    const was = JSON.stringify(shop)
    if (anew || !asked || shop.doing?.what || Date.now() - asked > 300000) await visit()
    const now = (await ivx.call("plugins").catch(() => ({}))).plugins
    if (!now) return false
    const can = {}
    for (const {name, settings} of now)
        if (settings && name !== "settings") {
            const its = await ivx.call("settings_of", {name}).catch(() => null)
            if (its?.settings) can[name] = {declared: its.declared, settings: its.settings}
            else if (sets[name]) can[name] = sets[name]     // it is away: as it was
        }
    if (JSON.stringify([now, can]) === JSON.stringify([car, sets])) return JSON.stringify(shop) !== was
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
// A person changed a plugin of the car. Live's card says "installing…" until this has an answer. With a plugin that is new the System UI
// starts anew, and this page: then the marketplace's `last` says it.
const Changes = {plugin_install: "plugin_install", plugin_upgrade: "plugin_install", plugin_uninstall: "plugin_remove", plugin_market_update: "market_refresh"}
async function change(action, name) {
    const what = {plugin_install: "install", plugin_remove: "remove", market_refresh: "refresh"}[Changes[action]]
    const answer = await ivx.call(Changes[action], name ? {name} : {}).catch(() => null)
    if (!answer) return {error: "no answer: nobody knows whether it is done"}
    if (!answer.done) return {error: answer.said}
    for (;;) {      // each look while it is at it, the row says so; what came of it is told below, with `wrong` known
        await visit()
        if (shop.doing?.what !== what || shop.doing?.name !== name) break
        say()
        await new Promise(yes => setTimeout(yes, 1000))
    }
    wrong = shop.last.what === what && shop.last.name === name && !shop.last.done ? shop.last.said : ""
    tell(await look() || true)
    return wrong ? {error: wrong} : {ok: true}
}
// DEVELOPMENT DOOR. A second marketplace typed in Settings is a tool for an attacker who reaches the screen or the shell's socket: it
// points the car at a server of their choosing. It is safe only while every package must still be signed by the fleet's release key.
// Remove the request, the stored file and the Settings path before any car goes to a person (owner, 27 Dec 2026).
// Only where the car's marketplace has the door (`source` in what it tells, market/README.md): Live's Add with an http(s) address sets
// it, and it stands in the card's list beside the car's own, with Remove. Anything else that is added stays as before.
const Second = "a second marketplace, for testing"
const opens = (action, arg) => !!shop.source && (action === "plugin_market_add" && /^https?:\/\/\S+$/i.test(arg) ||
    action === "plugin_market_remove" && !!shop.source.server && arg === shop.source.server)
async function door(server) {
    const answer = await ivx.call("market_source", {server}).catch(() => null)
    if (!answer) return {error: "no answer: nobody knows whether it is done"}
    if (!answer.done) return {error: answer.said || "it was not taken"}
    await visit()       // what it said is the marketplace's `last`
    tell(true)
    return {ok: true}
}
// One of the car's own rows; undefined: Nina's.
async function row(action, arg) {
    const name = arg.split("@")[0], own = car.find(one => one.name === name)
    if (!shop.there || !own && !shop.offers.some(one => one.name === name)) return
    if (Changes[action]) return change(action, name)
    if (action === "plugin_restart") return (await ivx.call("plugin_restart", {name}).catch(() => null))?.done ? {ok: true} : {error: `${name} was not started again`}
    if (action === "plugin_test") return own?.state === "ready" ? (shop.last = {said: `${name} is ready`}, say(), {ok: true}) : {error: `${name}: ${own?.why || own?.state}`}
    setTimeout(say)     // the switch goes back
    return {error: "not in the car yet"}
}
// Two reads of Live's cards are asked on a clock: /api/recent (her bubble card's every 5 s, her activity's every 15 s) and the
// act surprises_read (every 30 s; its answer comes as an event, surprises_page). What they read changes only with her
// events, and each request leaves memory in the page until a full collection (bugs.md #16). So such a read is asked of her
// again only once one of her events came after it; before that it has the same answer, a copy of it, and surprises_read is
// not sent: its card has its page already. A card that is shown again and asks again has what is true now: her events since
// are what makes it ask her. Refused by her node (404: a car's Nina has no /api/recent, and logs each refusal), it is asked
// again only once her link came again: a new node.
const kept = new Map()      // a read's key -> its last answer, until one of her events
const refused = new Map()   // a read's key -> her node's refusal, until her link comes again
let heard = 0               // her events so far: an answer asked before the last one is not kept
const keyOf = (path, body) => path === "/api/recent" && body === undefined ? path
    : path === "/api/do" && body?.action === "surprises_read" ? "surprises_read" : ""
async function readKept(key, ...what) {
    if (kept.has(key)) return structuredClone(kept.get(key))
    if (refused.has(key)) return {...refused.get(key)}
    const asked = heard, answer = await ask(...what)
    if (asked !== heard || answer === null || typeof answer !== "object") return answer
    if (!answer.error) kept.set(key, structuredClone(answer))
    else if (/^not in (a|the) car/.test(answer.error)) refused.set(key, answer)   // nina.js says a 404 so, or her node does
    return answer
}
const anew = () => (kept.clear(), heard++)
hers.stream().addEventListener("ev", anew)
hers.stream().addEventListener("up", () => (anew(), refused.clear()))
hers.stream().addEventListener("down", () => (anew(), refused.clear()))

globalThis.__ninaTransport = {...hers, stream: () => stream, async call(at, path, body, ...more) {
    if (path === "/api/state") return state(at, path, body, ...more)
    const key = keyOf(path, body)
    if (key) return readKept(key, at, path, body, ...more)
    if (path === "/api/do" && opens(body?.action, (body?.arg ?? "").trim())) return door(body.action === "plugin_market_add" ? body.arg.trim() : "")
    if (path === "/api/do" && body?.action === "plugin_config") {
        const {plugin, values} = JSON.parse(body.arg)
        if (sets[plugin]) return set(plugin, values)
    }
    if (path === "/api/do" && shop.there && /^plugin_/.test(body?.action)) {
        if (body.action === "plugin_market_update") return change(body.action, "")
        if (body.action === "plugin_market_add") return {error: "not in the car: it has its own"}
        const answer = await row(body.action, body.arg ?? "")
        if (answer) return answer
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
function tell(changed) {
    if (changed?.cards) location.replace(location.href)     // Live makes a plugin's card as the page begins
    else if (changed) say()
}
async function again() {
    clearTimeout(soon)
    soon = setTimeout(again, shop.doing?.what ? 3000 : 30000)
    if (document.hidden || !told) return
    last = Date.now()
    tell(await look())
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
const point = name => {
    let tries = 50
    if (ivx.view && ivx.view !== ofPlugin(name)) ivx.look({view: wanted = ofPlugin(name)})
    const go = () => {
        const card = document.getElementById(`config-${name}`)
        if (!card?.checkVisibility()) return void (tries-- && setTimeout(go, 100))     // the page is still being made, or its group is on its way
        card.scrollIntoView({block: "start"})
        card.classList.add("configure")
        setTimeout(() => card.classList.remove("configure"), 1800)
    }
    go()
}
ivx.addEventListener("point", ({detail: {name}}) => point(name))
// Configure on a plugin's row is Live's own and goes to a card of the page: that may be in another group.
addEventListener("click", () => {
    const card = [...document.querySelectorAll("section.page.on > .configure[id^=config-]")].find(at => !at.checkVisibility())
    if (card) point(card.id.slice("config-".length))
})

// The car's own card, not Live's, last on the settings page: the car's software as Theia's UCM says it, asked of Nina
// (/api/software, IVX-PLT-UPD v0.1 §6). She answers and acts, UCM judges; the card holds nothing but what is on its screen.
// While a step is under way and the page is seen, it asks again every 2 s. An install may restart the page: the card then
// reads anew. A Nina that does not answer for it (an older one: 404, "not in the car") has no card. It is Live's Base
// (window.Nina, once Live has begun) and is put after Live's cards, which are not touched.
const UnderWay = ["checking", "downloading", "installing"]
const when = seconds => new Date(seconds * 1000).toLocaleString([], {day: "numeric", month: "short", hour: "2-digit", minute: "2-digit"})
const checked = s => s.checked_at ? `, checked ${when(s.checked_at)}` : ""
const Said = {
    unknown: s => `Software ${s.runs || "unknown"}` + checked(s),
    up_to_date: s => `Software ${s.runs || "unknown"} · up to date` + checked(s),
    checking: () => "Asking for an update…",
    offered: s => `${s.offered} is ready to install`,
    downloading: s => `Downloading ${s.offered}…`,
    // Before it lays anything the car waits, and UCM's reason says for what (ivx-bundle's parked: "waiting for the call to end")
    installing: s => /^waiting for ./.test(s.reason || "") ? `Waits ${s.reason.slice("waiting ".length)}` : `Installing ${s.offered}. Do not switch the car off.`,
    done: s => `Updated to ${s.runs}`,
    failed: s => `The update did not go in: ${s.reason}. The car runs ${s.runs}.`,
    no_server: s => `The update server cannot be reached: ${s.reason}`,
}
const sentence = why => why.charAt(0).toUpperCase() + why.slice(1) + "."
const software = (...asked) => globalThis.__ninaTransport.call("", "/api/software", ...asked)
let notHers = false     // she said that it is not hers: no card
function softwareCard(Base) {
    customElements.define("ivx-software-card", class extends Base {
        get css() { return ".line { margin: 2px 0 8px; } button:disabled { opacity: .45; }" }
        setConfig(c) {
            this.c = c
            const at = this.frame("explain", 2, "mdi:account-cog", "Software", "the car's own, and its updates")
            at.innerHTML = '<div class="line"></div><button class="go" hidden></button><div class="note park" hidden>Park the car to update</div><div class="note err msg"></div>'
            const icon = document.createElement("span")     // Live's drawings have none for it: one in their stroke
            icon.innerHTML = '<svg width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M12 3v11M7.5 9.5 12 14l4.5-4.5M4 15v3a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-3"/></svg>'
            this.root.querySelector(".icon ha-icon").replaceWith(icon)
            this.root.querySelector(".icon").addEventListener("click", event => event.stopImmediatePropagation(), true)     // nothing larger
            this.root.querySelector(".go").addEventListener("click", () => this.press())
            this.read()
        }
        part(name) { return this.root.querySelector(name) }
        async read() {
            clearTimeout(this.next)
            const s = await software({do: "state"}).catch(() => ({gone: true}))
            if (!this.isConnected) return
            if (s?.error === "not in the car" || s?.error === "not in a car") return void (notHers = true, this.remove())
            if (!s?.gone) this.show(s)      // Nina away a moment (she or the page restarts): what is on screen stays
            if (UnderWay.includes(this.step) && !document.hidden) this.next = setTimeout(() => this.read(), 2000)
        }
        show(s) {
            const shut = s?.valid === false     // this car has no update a person starts: UCM's reason, and no button
            const go = this.part(".go"), park = this.part(".park"), say = shut ? null : Said[s?.step]
            this.step = say ? s.step : ""
            this.offered = s?.offered
            this.part(".line").textContent = shut ? s.reason || "" : say ? say(s) : sentence(s?.error || "the update service does not answer")
            go.hidden = !say
            go.textContent = ["offered", "downloading", "installing"].includes(this.step) ? "Update" : "Check for update"
            park.hidden = !(this.step === "offered" && s.parked === false)
            go.disabled = UnderWay.includes(this.step) || !park.hidden
        }
        async press() {
            const go = this.part(".go"), msg = this.part(".msg")
            go.disabled = true
            msg.textContent = ""
            const r = await software(this.step === "offered" ? {do: "install", release: this.offered} : {do: "check"})
                .catch(() => ({error: "Nina does not answer"}))
            if (!this.isConnected) return
            msg.textContent = r?.error ? sentence(r.error) : r?.accepted ? "" : r?.reason || ""
            await this.read()
        }
    })
}
// The car's own card for day and night (ivx-docs IVX-HMI-DAY v0.1 §2, Settings › Appearance): Auto, Light or Dark. It draws and
// sends; Nina keeps the choice in the one profile and tells the System UI, which shows it (system-ui/Appearance.h). Asked of her as
// the software is, /api/appearance: {do: "state"} → {choice}; {do: "set", choice: "auto"|"light"|"dark"} → {done: true, choice}, or
// {done: false, reason}, or {error}. What it shows lit is her word, not the press; what she answers otherwise is its last line. What
// the screen shows now is the page's own (ivx.mode).
const Choices = [["auto", "Auto"], ["light", "Light"], ["dark", "Dark"]]
const Meant = {
    auto: "Auto follows the sun where the car is: light from sunrise to sunset, dark at night.",
    light: "Fixed: stays light until you choose Auto again.",
    dark: "Fixed: stays dark until you choose Auto again.",
}
const appearance = (...asked) => globalThis.__ninaTransport.call("", "/api/appearance", ...asked)
function appearanceCard(Base) {
    customElements.define("ivx-appearance-card", class extends Base {
        get css() {
            return `.modes { display: grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 4px; padding: 4px; margin: 2px 0 10px;
                        border-radius: 26px; background: var(--ivx-surface); }
                .modes button { height: 44px; padding: 0; border-radius: 22px; background: transparent; color: var(--ivx-text); font-size: 17px; font-weight: 600; }
                .modes button[aria-pressed=true] { background: var(--ivx-accent); color: var(--ivx-accent-text); text-shadow: none; }
                .modes button:disabled { opacity: .45; } .line { margin: 0 0 4px; } .now b { color: var(--ivx-text); font-weight: 600; }`
        }
        setConfig(c) {
            this.c = c
            const at = this.frame("explain", 2, "mdi:theme-light-dark", "Appearance", "day and night")
            at.innerHTML = '<div class="modes" role="group" aria-label="Colour scheme">' +
                Choices.map(([key, word]) => `<button class="${key}" aria-pressed="false">${word}</button>`).join("") +
                '</div><div class="note line"></div><div class="note now"></div><div class="note err msg"></div>'
            const icon = document.createElement("span")     // Live's drawings have none for it: a sun and a moon in their stroke
            icon.innerHTML = '<svg width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="4.5"/><path d="M12 2.5v2M12 19.5v2M2.5 12h2M19.5 12h2M5.3 5.3l1.4 1.4M17.3 17.3l1.4 1.4M5.3 18.7l1.4-1.4M17.3 6.7l1.4-1.4"/><path d="M12 7.5a4.5 4.5 0 0 1 0 9z" fill="currentColor"/></svg>'
            this.root.querySelector(".icon ha-icon").replaceWith(icon)
            this.root.querySelector(".icon").addEventListener("click", event => event.stopImmediatePropagation(), true)     // nothing larger
            for (const [key] of Choices) this.part(`.modes .${key}`).addEventListener("click", () => this.press(key))
            this.now = () => this.isConnected ? this.showNow() : ivx.removeEventListener("state", this.now)
            ivx.addEventListener("state", this.now)
            this.showNow()
            this.read()
        }
        part(name) { return this.root.querySelector(name) }
        showNow() { this.part(".now").innerHTML = `Now: <b>${ivx.mode === "day" ? "light" : "dark"}</b>` }
        show(choice) {
            if (!Meant[choice]) return
            this.choice = choice
            for (const [key] of Choices) this.part(`.modes .${key}`).setAttribute("aria-pressed", String(key === choice))
            this.part(".line").textContent = Meant[choice]
        }
        async read() {
            const s = await appearance({do: "state"}).catch(() => ({gone: true}))
            if (!this.isConnected || s?.gone) return     // Nina away a moment: what is on screen stays
            if (Meant[s?.choice]) this.show(s.choice)
            else this.part(".msg").textContent = sentence(s?.error || "Nina does not say which it is")
        }
        async press(choice) {
            const buttons = [...this.root.querySelectorAll(".modes button")], msg = this.part(".msg")
            buttons.forEach(b => b.disabled = true)
            msg.textContent = ""
            const r = await appearance({do: "set", choice}).catch(() => ({error: "Nina does not answer"}))
            if (!this.isConnected) return
            buttons.forEach(b => b.disabled = false)
            if (r?.done && Meant[r.choice]) this.show(r.choice)
            else msg.textContent = sentence(r?.error || r?.reason || "it was not kept")
        }
    })
}
const placing = setInterval(() => {
    const settings = document.querySelector("section.page[data-path=settings]"), Base = window.Nina?.Base
    if (!settings || !Base || !settings.children.length) return
    clearInterval(placing)
    if (!customElements.get("ivx-appearance-card")) appearanceCard(Base)
    const look = document.createElement("ivx-appearance-card")
    look.setConfig({})
    settings.append(look)
    if (notHers) return
    if (!customElements.get("ivx-software-card")) softwareCard(Base)
    const card = document.createElement("ivx-software-card")
    card.setConfig({})
    settings.append(card)
}, 200)
document.addEventListener("visibilitychange", () => document.hidden || document.querySelector("ivx-software-card")?.read())
// Live's cards in the car's palettes (live-look.js): her sheet, once her page has made it.
const dressing = setInterval(() => {
    const sheet = window.Nina?.ui?.sheet
    if (!sheet) return
    clearInterval(dressing)
    sheet.insertRule(Bubble, sheet.cssRules.length)
    import(new URL("/live-look.js", location.href).href).then(({dress}) => dress(sheet))     // from here, a script put in: by its whole name
}, 50)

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
