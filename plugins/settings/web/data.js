// What the settings page knows and what it asks, without a word of how it looks: Nina's settings by her transport (/-/nina.js), and the
// car's plugins, their settings and its marketplace by IVI Core (ivx.call). `data` tells "change" when something of it is another.
const hers = globalThis.__ninaTransport

export const data = new class extends EventTarget {
    known = false       // her state came once
    does = null         // the actions and preferences she takes here; null: she does not say, so all of them
    facts = {}          // {settings, personas}
    prefs = {}
    choices = {}
    car = []            // IVI Core's plugins
    sets = {}           // by a plugin's name what can be set of it: {declared, settings, panel}
    shop = {}           // the car's marketplace; not `there`: its plugins are as built in
    checked = {at: 0, wrong: ""}   // when the marketplace was last asked for its list, as far as this page knows, and why it did not come since
    seen = false        // the car was asked for both
    can(action) { return !this.does || this.does.includes(action) }
}
const changed = () => data.dispatchEvent(new Event("change"))
const pause = ms => new Promise(yes => setTimeout(yes, ms))

// ---- Nina
// The plugin's view takes only so many calls at once (NodeModel.h, MaxCalls): what is over waits its turn. The first question waits
// for her, not for long: just started she is not there yet.
let going = 0, asking = 0
const waiting = []
const there = new Promise(yes => {
    hers.stream().addEventListener("up", yes, {once: true})
    setTimeout(yes, 3000)
})
export async function ask(path, body) {
    await there
    if (going >= 4) await new Promise(turn => waiting.push(turn))
    else ++going
    try { return await hers.call("", path, body) }
    finally { waiting.length ? waiting.shift()() : --going }
}
export async function read() {
    clearTimeout(asking)
    const all = await ask("/api/state").catch(() => null)
    // Just started, she answers before she has her settings: once more, until they are there.
    if (!all?.facts?.settings) return void (asking = setTimeout(read, document.hidden ? 5000 : 1000))
    Object.assign(data, {known: true, does: all.does ?? null, facts: all.facts, prefs: all.prefs ?? {}, choices: all.choices ?? {}})
    changed()
}
hers.stream().addEventListener("up", read)     // there again, or something she told was missed (PageView.h)
hers.stream().addEventListener("ev", ({data: text}) => {
    const {ev, ...fact} = JSON.parse(text)
    if (ev !== "settings" && ev !== "personas") return
    data.facts = {...data.facts, [ev]: {...data.facts[ev], ...(fact.list ? {waits_for: ""} : {}), ...fact}}      // who is waited for is told only while so
    changed()
})
// A change of hers: "" when she took it, else why not, in her words. What it changed in her preferences is read, for no event has them.
export async function act(action, arg = "") {
    const answer = await ask("/api/do", {action, arg}).catch(() => null)
    return !answer ? "Nina does not answer" : answer.error ? String(answer.error) : ""
}
export async function prefer(change) {
    const answer = await ask("/api/prefs", change).catch(() => null)
    const wrong = !answer ? "Nina does not answer" : answer.error ? String(answer.error) : ""
    await read()
    return wrong
}

// ---- the plugins of the car
const asked = ({done, said}) => { data.checked = done ? {at: Date.now(), wrong: ""} : {...data.checked, wrong: said || "the marketplace cannot be reached"} }
// The marketplace is asked now and then, and while it is at work: each question starts a program there.
let looked = 0
async function visit() {
    looked = Date.now()
    const was = data.shop, now = await ivx.call("market").catch(() => null)
    if (!now) return
    data.shop = now
    // The car's own timer asks too. What is over is told for two minutes, without its time: so seen for the first time it is of now.
    if (now.last?.what === "refresh" && now.doing?.what !== "refresh" && (was.doing?.what === "refresh" || JSON.stringify(was.last) !== JSON.stringify(now.last))) asked(now.last)
}
const whole = () => JSON.stringify([data.car, data.sets, data.shop])
export async function look(anew) {
    const was = whole()
    if (anew || !looked || data.shop.doing?.what || Date.now() - looked > 300000) await visit()
    const now = (await ivx.call("plugins").catch(() => null))?.plugins
    if (now) {
        const can = {}
        for (const {name, settings} of now)
            if ((settings || name === "google") && name !== "settings") {        // Google's account has a subject of its own, without a setting
                const its = await ivx.call("settings_of", {name}).catch(() => null)
                if (its?.settings) can[name] = {declared: its.declared ?? [], settings: its.settings, panel: its.panel ?? null, state: its.state ?? null}
                else if (data.sets[name]) can[name] = data.sets[name]      // it is away: as it was
            }
        data.car = now
        data.sets = can
    }
    const first = !data.seen
    data.seen = true
    if (first || whole() !== was) changed()
}
// IVI Core says when something of a plugin is another; what a plugin changes and tells nobody is seen within half a minute. Nobody
// looks: nothing is asked.
let last = 0, soon = 0
async function turn() {
    clearTimeout(soon)
    soon = setTimeout(turn, data.shop.doing?.what ? 3000 : 30000)
    if (document.hidden) return
    last = Date.now()
    await look()
}
const others = () => {
    clearTimeout(soon)
    soon = setTimeout(turn, Math.max(100, last + 2000 - Date.now()))       // a plugin that plays may change all the time
}
ivx.addEventListener("others", others)
document.addEventListener("visibilitychange", others)

const later = (a, b) => a.localeCompare(b, "en", {numeric: true}) > 0
const offers = () => data.shop.there && data.shop.valid ? data.shop.offers ?? [] : []
// Every plugin there is to show, by its name: the car's own, what its marketplace has beside them, and what Nina has of her own.
//   {name, category, about, version, avatar, next, state, why, here, car, own, off, removable, process}
// next: a newer version that can be had. here: it is in the car. car: it is the car's to change, not Nina's. own: it comes with the car. avatar: its
// picture, an address for an image, or none. off: a person switched it off; undefined where the car has no such switch.
export function plugins() {
    const own = data.car.map(one => {
        const offer = offers().find(at => at.name === one.name)
        return {...one, avatar: one.avatar || offer?.avatar || "", here: true, car: true, own: one.removable === false, next: offer && later(offer.version, one.version) ? offer.version : ""}
    })
    const more = offers().filter(at => !own.some(one => one.name === at.name)).map(at => ({...at, here: false, car: true, next: ""}))
    const market = data.facts.settings?.market ?? {}, all = [...own, ...more]
    const herOwn = [...(market.available ?? []), ...(market.installed ?? [])].filter((at, n, list) => list.findIndex(one => one.name === at.name) === n)
        .filter(at => !all.some(one => one.name === at.name))
        .map(at => {
            const got = market.installed?.find(one => one.name === at.name)
            return {name: at.name, category: at.category || "skills", about: at.description ?? "", version: got?.version || at.version || "", next: "", state: got?.state || "ready",
                    why: got?.error ?? "", own: !!(at.builtin || at.shipped), here: !!(got || at.installed || at.builtin || at.shipped), car: false, removable: false, process: false}
        })
    return [...all, ...herOwn]
}
// What the marketplace is doing with a plugin ("install", "remove", "on", "off"), and what came of the last (two minutes, market/README.md).
export const doing = name => data.shop.there && data.shop.doing?.name === name ? data.shop.doing.what : ""
export const came = name => data.shop.there && data.shop.last?.name === name && ["install", "remove"].includes(data.shop.last.what) ? data.shop.last : null

// Asked by a person: "install" (or the newer version), "remove", "on" and "off" (it stays installed: its page is closed, and Nina does not use it), of a
// plugin; "refresh", of the marketplace. It says that it has begun, and
// what came of it is the marketplace's `last`. With a plugin that is new the System UI may start anew, and this page.
const Asks = {install: "plugin_install", remove: "plugin_remove", on: "plugin_switch", off: "plugin_switch", refresh: "market_refresh"}
export async function change(what, name = "") {
    const answer = await ivx.call(Asks[what], !name ? {} : Asks[what] === "plugin_switch" ? {name, on: what === "on"} : {name}).catch(() => null)
    const wrong = !answer ? "no answer: nobody knows whether it is done" : answer.done ? "" : answer.said || "it was not taken"
    if (wrong && what === "refresh") { asked({said: wrong}); changed() }
    if (wrong) return wrong
    for (;;) {
        await visit()
        changed()
        if (data.shop.doing?.what !== what || (data.shop.doing?.name ?? "") !== name) break
        await pause(1000)
    }
    await look()
    changed()
    const end = data.shop.last
    if (what === "refresh" && end?.what === what) { asked(end); changed() }
    return end?.what === what && (end.name ?? "") === name && !end.done ? end.said : ""
}
// The marketplace's list is looked at, so it is asked for anew, once in three minutes at the most: the old one is shown meanwhile. Within them the car is
// asked what it has by now, for its timer or somebody else may have changed that; and another address is asked at once.
const address = () => data.shop.source?.server ?? ""
let fresh = -Infinity, of = ""
export async function freshen() {
    if (!data.shop.there || data.shop.doing?.what) return
    if (performance.now() - fresh < 180000) {
        await look(true)
        if (address() === of || data.shop.doing?.what) return
    }
    fresh = performance.now()
    of = address()
    change("refresh")
}
export async function restart(name) {
    return (await ivx.call("plugin_restart", {name}).catch(() => null))?.done ? "" : "it was not started again"
}
// The node of the plugin's own menu that its settings are on (view.configure): the shell opens it, and leads back.
export async function openPanel(name) {
    return (await ivx.call("settings_of", {name, open: true}).catch(() => null))?.done ? "" : "it cannot be opened now"
}
// What a plugin that is opened from Settings alone has for its page to call (ivi-core/README.md): Google's `again`.
export async function call(name, operation) {
    const answer = await ivx.call("settings_of", {name, call: operation}).catch(() => null)
    await look()
    return answer?.done ? "" : "it does not answer"
}
// One value of a plugin's settings; its own node takes it or not, and keeps it.
export async function set(name, key, value) {
    const answer = await ivx.call("settings_of", {name, set: {[key]: value}}).catch(() => null)
    const label = data.sets[name]?.declared.find(one => one.key === key)?.label ?? key
    if (!answer) return "no answer: nobody knows whether it was set"
    if (!answer.done) return answer.wrong ? `${label}: not taken` : "it could not be kept"
    await look()
    return ""
}
// DEVELOPMENT DOOR. A second marketplace typed in Settings is a tool for an attacker who reaches the screen or the shell's socket: it
// points the car at a server of their choosing. It is safe only while every package must still be signed by the fleet's release key.
// Remove the request, the stored file and the Settings path before any car goes to a person (owner, 27 Dec 2026).
// Only where the car's marketplace has the door (`source` in what it tells, market/README.md): an http(s) address sets it, "" takes it away.
export const door = () => data.shop.there && data.shop.source ? {server: data.shop.source.server ?? ""} : null
export const isAddress = text => /^https?:\/\/\S+$/i.test(text)
export async function source(server) {
    if (!door() || server && !isAddress(server)) return {error: "an address begins with https://"}
    const answer = await ivx.call("market_source", {server}).catch(() => null)
    if (!answer) return {error: "no answer: nobody knows whether it is done"}
    if (!answer.done) return {error: answer.said || "it was not taken"}
    await visit()
    changed()
    return {said: data.shop.last?.what === "source" ? data.shop.last.said : "it is done"}     // IVI Core's own answer has words for a refusal only
}

read()
turn()
