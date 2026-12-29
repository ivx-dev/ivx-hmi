// The subjects of the group Plugins: the marketplace, what can be updated, and what is installed, by its kind. And Google, which is among Nina's:
// there is the person's account, and among the Services the plugin.
import {data, plugins, doing, came, change, restart, openPanel, set, call, door, source, isAddress, look} from "./data.js"
import {esc, called, begun, sentence, sign, picture, button, off, toggle, chip, pick, back, warning, note, row, does} from "./parts.js"
import {slider, personOf, isHere} from "./hers.js"

const Hers = ["google", "nina-google"]
const Kinds = {car: ["Car", "map"], services: ["Services", "radio"], skills: ["Skills", "app"], persons: ["Persons", "person"]}
// A plugin says its place as BRANCH or BRANCH/GROUP. What belongs to the car has a branch of its own: its way, its phone, its cabin. A branch that is not
// known is a skill's, so that every plugin is somewhere.
const kindOf = one => (branch => Kinds[branch] ? branch : Branch[branch] ? "car" : "skills")((one.category || "").split("/")[0])
const Branch = {navigation: "map", phone: "phone", cabin: "seat", climate: "seat", management: "wrench"}, Group = {google: "google", information: "news", devices: "wrench"}
const signOf = one => (([branch, group]) => Group[group] ?? Branch[branch] ?? Kinds[kindOf(one)][1])((one.category || "").split("/"))
// Its picture; where it has none, the sign of its kind on a ground of its own, by its name always the same.
const Hues = ["--ivx-blue", "--ivx-cyan", "--ivx-green", "--ivx-yellow", "--ivx-orange", "--ivx-magenta", "--ivx-violet", "--ivx-red"]
const hue = name => Hues[[...name].reduce((sum, at) => (sum * 31 + at.codePointAt(0)) % 9973, 7) % Hues.length]
const avatar = one => `<span class="ava" style="--hue: var(${hue(one.name)})" aria-hidden="true">${sign(signOf(one))}${picture(one.avatar)}</span>`
// Its name for a person is its view's title; without one, and in an older listing, the name it has for the machine: "android-auto" is Android Auto.
// This page's own plugin has Nina for a title, whose settings they are.
const named = one => one.name === "settings" ? "Settings" : one.title || called(one.name).replace(/ ./g, at => at.toUpperCase())
const find = name => plugins().find(one => one.name === name)
const mine = () => plugins().find(one => one.here && Hers.includes(one.name))
// Where a plugin's settings are: the group and the subject.
export const placeOf = name => Hers.includes(name) ? ["nina", "google"] : ["plugins", (one => !one ? "" : one.here ? kindOf(one) : "market")(find(name))]

const ready = one => !one.state || one.state === "ready"
const down = one => !one.off && !ready(one)
const settable = one => Hers.includes(one.name) || !!(data.sets[one.name]?.declared.length || data.sets[one.name]?.panel)
const busy = one => ({install: "Installing…", remove: "Uninstalling…"})[doing(one.name)] ?? ""
const state = one => busy(one) || (one.off ? "Off" : !ready(one) ? called(one.state) : one.next ? "Update" : one.own ? "Built in" : "Installed")
// What came of the last change of it, as the marketplace says it: a good word a while, a reason why not.
function told(one, ui) {
    if (ui.said?.of === one.name) return ui.said.bad ? warning(esc(sentence(ui.said.text))) : note(esc(sentence(ui.said.text)))
    const last = came(one.name)
    if (!last || busy(one)) return ""
    return !last.done ? warning(esc(sentence(last.said))) : last.what === "install" && one.here ? note("Installed.") : ""
}
const canHave = one => one.car && data.shop.there && (!one.here || one.next)
const have = (one, words) => button(["change", "install", one.name], busy(one) || words, "go", off(!!data.shop.doing?.what))

function tile(one, ui) {
    const main = busy(one) ? button(["open", one.name], busy(one), "", "disabled") : canHave(one) ? have(one, one.here ? "Update" : "Install") : down(one) && one.process ? button(["restart", one.name], "Restart", "go")
        : button(["open", one.name], settable(one) ? "Settings" : "Details")
    const words = told(one, ui)
    return `<div class="tile snap" data-tile="${esc(one.name)}"><button class="open" ${does("open", one.name)}><span class="t">${avatar(one)}<span>${esc(busy(one) || (one.here ? state(one) : Kinds[kindOf(one)][0]))}</span></span><b>${esc(named(one))}</b>${words || `<span>${esc(begun(one.about))}</span>`}</button>${main}</div>`
}

// ---- one plugin: what it is, what a person can set of it, and what can be done with it
const shown = (is, value) => is.kind === "toggle" ? value ? "On" : "Off" : String(value ?? "")
const label = one => esc(one.unit ? `${one.label} (${one.unit})` : one.label)
const whole = is => [is.min, is.max, is.value].every(Number.isInteger)
function control(plugin, one, is) {
    const at = [plugin, one.key], notes = one.note ? esc(one.note) : ""
    if (is.kind === "toggle") return toggle(["set", ...at, !is.value], is.value, label(one), notes)
    if (is.kind === "choice") return pick(["pick", one.key], label(one), esc(is.value))
    if (is.kind === "number") {
        const step = whole(is) ? 1 : (is.max - is.min) / 100, to = by => Math.min(is.max, Math.max(is.min, Math.round((is.value + by) * 1000) / 1000))
        return `<div class="field number">${button(["set", ...at, to(-step)], "−", "sq", `aria-label="Less" ${off(is.value <= is.min)}`)}${slider(["set", ...at], label(one), is.min, is.max, step, is.value, esc(is.value))}${
            button(["set", ...at, to(step)], "+", "sq", `aria-label="More" ${off(is.value >= is.max)}`)}</div>`
    }
    return `<div class="field write"><span>${label(one)}</span><div>${typed(`${plugin}.${one.key}`, is.value, String(is.default ?? ""))}${button(["write", ...at], "Save", "go", off(!ivx.typing))}</div>${notes ? `<span>${notes}</span>` : ""}</div>`
}
const typed = (key, value, hint) => `<input class="text" data-text="${esc(key)}" value="${esc(value)}" placeholder="${ivx.typing ? esc(hint) : "Park the car to type"}" aria-label="${esc(key)}" autocapitalize="off" autocomplete="off" spellcheck="false" ${off(!ivx.typing)}>`

function detail(one, ui) {
    const its = data.sets[one.name], choice = its && ui.pick && its.settings[ui.pick]?.kind === "choice" ? its.settings[ui.pick] : null
    if (choice) {
        const words = its.declared.find(at => at.key === ui.pick)
        return {head: back(["pick", ""], `${esc(named(one))}: ${label(words)}`), body: `<div class="grid options">${choice.options.map(at => chip(["set", one.name, ui.pick, at], at === choice.value, esc(at))).join("")}</div>${told(one, ui)}`}
    }
    const lit = ({on: true, off: false})[doing(one.name)] ?? !one.off      // while it is being switched, as it will be
    // Every plugin has the same in the same place. What comes with the car is always on and stays.
    const acts = !one.here ? canHave(one) ? have(one, "Install") : "" : one.car ? (down(one) ? one.process ? button(["restart", one.name], "Restart", "go") : "" : one.off ? "" : button(["test", one.name], "Test")) +
        (!one.own && one.off !== undefined ? `<button class="onoff" role="switch" aria-checked="${lit}" aria-label="${esc(named(one))}" ${does("on", one.name, one.off)} ${off(!!data.shop.doing?.what)}><span>${lit ? "On" : "Off"}</span><i></i></button>` : "") +
        (canHave(one) ? have(one, "Update") : "") +
        (!one.own && data.shop.there ? ui.sure === one.name ? button(["change", "remove", one.name], "Sure?", "sure") : button(["sure", one.name], busy(one) || "Uninstall", "", off(!!busy(one))) : "") : ""
    const fields = one.off ? "" : its?.declared.filter(at => its.settings[at.key]).map(at => control(one.name, at, its.settings[at.key])).join("") ?? ""
    const person = one.here && !one.off && personOf(one.name), panel = its?.panel && !one.off ? button(["panel", one.name], `${esc(its.panel.name)}${sign("next")}`, "go") : ""     // among its fields, where it has any
    // One without a button in the bar and without settings: how it is, in its own words, and what it offers a person to press.
    const is = !one.off && !down(one) && typeof its?.state?.headline === "string" && its.state.headline ? its.state : null, offer = is?.offer?.call && is.offer.name ? is.offer : null
    const more = Hers.includes(one.name) && one.here ? `<div>${button(["go", "nina", "google"], "Google account", "go")}</div>` : panel && !fields ? `<div>${panel}</div>`
        : is ? `<div><p class="said">${esc(sentence(is.headline))}</p>${is.advice ? note(esc(is.advice)) : ""}${offer ? button(["offer", one.name, offer.call], esc(offer.name), "go") : ""}</div>`
        : person && data.can("persona") ? `<div>${button(["person", person.name], isHere(person) ? `${esc(named(one))} is here` : `Let ${esc(named(one))} stand in`, "go", off(isHere(person)))}</div>` : ""
    const last = told(one, ui) || (words => words ? note(words) : "")(one.off ? "Off: its page is closed and Nina does not use it. It stays installed." : (one.next ? `Version ${esc(one.next)} is ready. ` : "") + (one.own ? "It comes with the car: always on, updated, never uninstalled."
        : !one.here ? "From this car’s marketplace." : person ? "Voice, mood and outfit are set in the group Nina." : fields || more ? "" : "Nothing to set here."))
    const about = `<p class="said">${esc(sentence(one.about))}</p>`
    return {head: `${back(["open", ""], esc(named(one)), avatar(one))}<span class="sub">${esc(one.version)}</span>`, acts,
        body: (down(one) && one.why ? warning(esc(sentence(one.why))) : "") + (kindOf(one) === "persons" ? `<div class="pers"><span class="face" aria-hidden="true">${esc(named(one).charAt(0))}${picture(personOf(one.name)?.picture || one.avatar)}</span><div>${about}${more}${last}</div></div>`
            : `${fields ? "" : about}${more}${fields ? `<div class="grid pair fields">${panel}${fields}</div>` : ""}${last}`)}
}

const kind = key => ({id: key, icon: Kinds[key][1], name: Kinds[key][0], there: () => data.seen, view(ui) {
    const all = plugins().filter(one => one.here && kindOf(one) === key), open = all.find(one => one.name === ui.open)
    if (open) return detail(open, ui)
    return {sub: `${all.length} installed`, acts: button(["go", "plugins", "market"], `${sign("plus")}Add plugins`),
        body: all.length ? row(key, all.map(one => tile(one, ui)).join("")) : `<p class="said">None of these is installed.</p>`}
}})
// How old the list is, or why no newer one came.
const checked = () => {
    const {at, wrong} = data.checked, minutes = Math.floor((Date.now() - at) / 60000)
    return data.shop.doing?.what === "refresh" ? "Checking…" : wrong ? sentence(wrong) : !at ? "" : minutes < 1 ? "Checked just now" : minutes < 60 ? `Checked ${minutes} min ago` : `Checked ${Math.floor(minutes / 60)} h ago`
}
const again = () => button(["change", "refresh", ""], "Check again", "", off(!!data.shop.doing?.what))
// All that can be installed and is not yet, of whatever kind. One that was just installed is still open here: it has its switch and Uninstall now.
const market = {id: "market", icon: "shop", name: "Marketplace", there: () => data.seen, view(ui) {
    if (ui.sources && data.shop.there) return sources(ui)
    const open = plugins().find(one => one.name === ui.open)
    if (open) return detail(open, ui)
    const all = plugins().filter(one => !one.here && canHave(one)), last = data.shop.last
    const nothing = !data.shop.there ? "No marketplace can be reached from this car." : !data.shop.valid ? "The marketplace’s list is not there or out of date." : ""
    const news = last?.what === "install" && last.done && find(last.name)?.here ? `${named(find(last.name))} is installed.` : all.length ? `${all.length} you can install` : "", age = checked()
    return {sub: [news, age].filter(Boolean).map(esc).join(news.endsWith(".") ? " " : " · "), age: true, acts: (data.shop.there ? button(["sources", true], "Sources") : "") + again(),
        body: nothing ? warning(esc(nothing)) : all.length ? row("market", all.map(one => tile(one, ui)).join("")) : `<p class="said">Everything the marketplace has is installed.</p>`}
}}
const updates = {id: "updates", icon: "down", name: "Updates", there: () => data.seen, view(ui) {
    const all = plugins().filter(one => one.here && one.next || one.here && doing(one.name) === "install")
    return {sub: esc(checked()), age: true, acts: again(),
        body: all.length ? row("updates", all.map(one => `<div class="field ro snap">${avatar(one)}<span><b>${esc(named(one))}</b>${busy(one) ? "" : ui.said?.of === one.name && ui.said.bad ? esc(sentence(ui.said.text))
            : came(one.name)?.done === false ? esc(sentence(came(one.name).said)) : `${esc(one.version)} to ${esc(one.next)}`}</span>${have(one, "Update")}</div>`).join(""), "ups")
            : data.shop.there && data.shop.valid ? `<p class="said">Every plugin is up to date.</p>` : warning(data.shop.there ? "The marketplace’s list is not there or out of date: check again." : "No marketplace can be reached from this car.")}
}}
function sources(ui) {
    const second = door(), more = data.facts.settings?.market?.marketplaces ?? []
    return {head: `${back(["sources", false], "Sources")}<span class="sub">Where plugins come from</span>`, body: `<div class="field ro first">${sign("ok")}<span><b>This car’s marketplace</b>Official; every package is signed</span></div>` +
        more.map(one => `<div class="field ro">${sign("shop")}<span><b>${esc(one.name)}</b>${esc(one.from)}</span></div>`).join("") +
        (second ? `<div class="field second"><b>A second one, for testing</b><div>${second.server ? `<span>${esc(second.server)}</span>${button(["source", ""], "Remove")}` : `${typed("address", "", "https://market.example")}${button(["add source"], "Add", "go", off(!ivx.typing))}`}</div></div>` : "") +
        (ui.said?.of === "source" ? ui.said.bad ? warning(esc(sentence(ui.said.text))) : note(esc(sentence(ui.said.text))) : second ? note("Adding one means trusting its owner: its plugins run on this screen.") : "")}
}
// Opened, their list is asked for anew.
export const listed = id => id === "market" || id === "updates"
export const subjects = [market, updates, ...Object.keys(Kinds).map(kind)]

// ---- the person's Google account: what its plugin says of it (ivx-plugin-google: its page's state). It reads the calendar and the tasks; a sign-in is made
// elsewhere, so there is no button for one.
const Account = {
    "no sign-in": ["Nobody is signed in to Google in this car.", "The calendar and the tasks stay empty."], ended: ["The Google sign-in has ended.", "The calendar and the tasks went with it."],
    asking: ["Asking Google…", "What was read before stays."], off: ["Signed in, and nothing of Google is used."], "not granted": ["The sign-in allows neither the calendar nor the tasks."], well: ["Signed in, and it answers."],
}
const Not = {"no sign-in": "Not signed in", off: "Not used", "not granted": "Not allowed by the sign-in", asking: "Asking…", unreachable: "Not read yet", refused: "Refused by Google", ended: "The sign-in has ended"}
function part(name, is, one, many) {
    const ago = is?.minutes_ago, read = ago === undefined ? "" : ago < 1 ? "read just now" : `read ${ago} min ago`, counts = ["well", "unreachable"].includes(is?.phase) && read
    return `<div class="field ro"><span><b>${name}</b>${[counts ? `${is.count} ${is.count === 1 ? one : many}` : Not[is?.phase] ?? "", read].filter(Boolean).join(", ")}</span></div>`
}
export const google = {id: "google", icon: "google", name: "Google", there: () => !!mine(), view(ui) {
    const one = mine(), is = data.sets[one.name]?.state, phase = is?.phase, sub = "Calendar and tasks", wrong = ui.said?.of === one.name && ui.said.bad ? warning(esc(sentence(ui.said.text))) : ""
    if (one.off || down(one) || !phase) return {sub, body: `${down(one) ? warning(esc(sentence(one.why || state(one)))) : `<p class="said">${one.off ? "Google is switched off." : "Google’s part of the car says nothing of the account."}</p>`}`}
    const parts = ["well", "unreachable", "refused"].includes(phase) ? `<div class="grid account">${part("Calendar", is.calendar, "event in the next month", "events in the next month")}${part("Tasks", is.tasks, "open task", "open tasks")}</div>` : ""
    const [first, then] = Account[phase] ?? [], words = first ? `<p class="said">${first}</p>` : warning(phase === "refused" ? "Google answers, but does not give everything." : "Google cannot be reached now.")
    return {sub, body: `${words}${then ? note(then) : ""}${parts}${wrong}${phase === "no sign-in" ? "" : `<div class="foot">${button(["google again", one.name], "Check again", "", off(phase === "asking"))}</div>`}`}
}}

const say = (ui, of, text, bad = true) => { ui.said = text ? {of, text, bad} : null }
export const actions = {
    sources: (ui, yes) => { ui.sources = yes; ui.said = null },
    open: (ui, name) => { ui.open = name; ui.pick = ui.sure = ""; ui.said = null },
    sure: (ui, name) => { ui.sure = name },
    change: async (ui, what, name) => { ui.sure = ""; ui.said = null; ui.draw()
        const why = await change(what, name)
        if (what === "remove" && !why && ui.open === name) ui.open = ""      // back to the list
        say(ui, name || "refresh", why)
    },
    on: async (ui, name, on) => { const why = await change(on ? "on" : "off", name); say(ui, name, why || (on ? "On again" : ""), !!why) },
    "google again": async (ui, name) => say(ui, name, await call(name, "again")),
    restart: async (ui, name) => { const why = await restart(name); say(ui, name, why || "it starts again", !!why) },
    test: async (ui, name) => { await look(); const one = find(name); say(ui, name, one && ready(one) ? `${named(one)} is ready` : one?.why || one?.state || "it is not there", !(one && ready(one))) },
    offer: async (ui, name, operation) => say(ui, name, await call(name, operation)),
    panel: async (ui, name) => say(ui, name, await openPanel(name)),
    set: async (ui, name, key, value) => { const why = await set(name, key, value); if (!why && ui.pick === key) ui.pick = ""; say(ui, name, why) },
    // As typed; nothing is what it comes with.
    write: async (ui, name, key) => {
        const is = data.sets[name].settings[key], text = ui.typed[`${name}.${key}`] ?? is.value, why = await set(name, key, text === "" ? is.default : text)
        if (!why) delete ui.typed[`${name}.${key}`]
        say(ui, name, why || "Kept", !!why)
    },
    source: async (ui, server) => { const answer = await source(server); if (!answer.error) delete ui.typed.address; say(ui, "source", answer.error ?? answer.said, !!answer.error) },
    "add source": (ui) => {
        const server = (ui.typed.address ?? "").trim()
        return isAddress(server) ? actions.source(ui, server) : say(ui, "source", "an address begins with https://")
    },
}
