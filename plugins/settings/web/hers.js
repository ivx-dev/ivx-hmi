// The subjects of the group Nina: who is here, what wakes her, when she speaks up, her temperament and her sound bubble. A control is here
// only if she takes its action in this car (`data.can`).
import {data, act, prefer, read} from "./data.js"
import {esc, called, sign, picture, button, off, toggle, chip, pick, back, steps, row, does} from "./parts.js"

const settings = () => data.facts.settings ?? {}
const people = () => data.facts.personas ?? {}
const list = () => people().list ?? []
const here = () => list().find(one => one.name === people().active) ?? list()[0]
const said = () => esc(here()?.said ?? "Nina")
const word = text => esc(called(text))

const plugin = one => `persona-${one.name.toLowerCase()}`       // a person's, by its name (protocol/README.md)

// ---- who is here. A choice of the person who is: {title, now, options: [value, words], take(value)}; none where there is nothing to choose.
const Choices = {
    voice() {
        const one = here(), own = " "
        if (!data.can("persona_voice") || !one) return null
        const voices = [...new Set([one.alternative, ...(people().voices ?? [])])].filter(at => at && at !== one.voice)
        return voices.length ? {title: "Voice", now: one.chosen_voice || own, options: [[own, "Own voice"], ...voices.map(at => [at, esc(at)])], take: to => act("persona_voice", `${one.name} ${to}`)} : null
    },
    mood() {
        const one = here()
        if (!data.can("persona_hold") || !one?.moods?.length) return null
        return {title: "Mood", now: one.hold ?? "", options: [["", "By her days"], ...one.moods.map(at => [at, word(at)])], take: to => act("persona_hold", `${one.name} ${to}`)}
    },
    outfit() {
        const one = here()
        if (!data.can("persona_attire") || !(one?.attires?.length > 1)) return null
        return {title: "Outfit", now: one.attire || one.attires[0], options: one.attires.map(at => [at, word(at)]), take: to => act("persona_attire", `${one.name} ${to}`)}
    },
    look() {
        const arts = settings().personas ?? []
        if (!data.can("look") || !arts.length) return null
        return {title: "Her look", now: settings().persona || "auto", options: [["auto", "By her mood"], ...arts.map(at => at.split(":")).map(([art, mood]) => [art, word(art) + (mood && mood !== art ? ` (${esc(mood)})` : "")])],
                take: to => act("look", to).then(why => (why || read(), why))}
    },
}
const who = {id: "who", icon: "person", name: "Person", there: () => list().length > 0, view(ui) {
    const open = ui.pick && Choices[ui.pick]?.()
    if (open) return {head: back(["pick", ""], `${said()}: ${open.title.toLowerCase()}`),
        body: `<div class="grid options">${open.options.map(([value, words]) => chip(["choose", ui.pick, value], value === open.now, words)).join("")}</div>`}
    const choices = Object.entries(Choices).map(([key, of]) => [key, of()]).filter(([, of]) => of)
    // Each is a plugin of its own, and there only while installed. The picture is the car's to serve, Nina's own too, in the look that was chosen
    // for her; on a desktop it is not there, and a letter stands for it.
    const look = settings().persona, large = one => one.picture || (one.stands_in ? "" : `/-/face/nina/${look && look !== "auto" ? look : "graphite"}`)
    const tiles = list().map(one => `<button class="who snap" ${does("person", one.name)} aria-pressed="${one.name === here().name}" aria-label="${esc(one.said || called(one.name))}" ${off(!data.can("persona"))}>` +
        `<span class="face" aria-hidden="true">${esc((one.said || called(one.name)).charAt(0))}${picture(large(one))}</span>${esc(one.said || called(one.name))}</button>`)
    // Who was chosen and is not installed is waited for.
    const waits = people().waits_for
    return {body: row("who", tiles.join(""), "people") + (waits ? `<div class="waits"><p>${word(waits)} is not installed. Nina is here until then.</p>${button(["go", "plugins", "market"], "Marketplace")}</div>` : "") + (choices.length ? `<div class="picks">${choices.map(([key, of]) =>
        pick(["pick", key], of.title, of.options.find(([value]) => value === of.now)?.[1] ?? esc(of.now))).join("")}</div>` : "")}
}}

// ---- what wakes her and what she takes in
const wakes = () => !!data.choices.wake_word && data.can("wake_word"), filters = () => !!data.choices.noise_filter && data.can("noise_filter")
const hearing = {id: "hear", icon: "ear", name: "Hearing you", there: () => wakes() || filters(), view() {
    const on = !!data.prefs.wake_word, next = wakes() && on !== (data.choices.wake_word[0] === "on")
    return {sub: "What wakes her, and what she takes in", acts: next && data.can("plugin_restart") ? button(["restart her"], "Restart her", "go") : "",
        body: `<div class="grid two-high">${wakes() ? toggle(["prefer", "wake_word", !on], on, `Sleeps until “Hey ${said()}”`, next ? "Takes hold at her next start." : "Only then does she listen to the cloud. Her name is fixed.") : ""}${
            filters() ? toggle(["prefer", "noise_filter", !data.prefs.noise_filter], data.prefs.noise_filter, "Noise filter", "Taps, clicks and typing never reach her: only a voice does.") : ""}</div>`}
}}

// ---- when she talks by herself
const Days = [[1, "M", "Monday"], [2, "T", "Tuesday"], [3, "W", "Wednesday"], [4, "T", "Thursday"], [5, "F", "Friday"], [6, "S", "Saturday"], [0, "S", "Sunday"]]
const spans = () => (settings().dnd?.spans ?? []).map(one => ({...one, days: one.days ?? []}))
function dayWords({days}) {
    if (!days.length || days.length === 7) return "Every day"
    if (days.length === 2 && days.includes(6) && days.includes(0)) return "Weekend"
    if (days.length === 5 && !days.includes(6) && !days.includes(0)) return "Weekdays"
    return Days.filter(([n]) => days.includes(n)).map(([, letter, name]) => days.length > 3 ? letter : name.slice(0, 2)).join(" ")
}
const quiet = dnd => !dnd?.now ? dnd?.on ? "On. Urgent things are still told." : "Plain things wait. Urgent ones are still told."
    : dnd.why === "phone" ? "On now, by your phone. Urgent things are still told." : dnd.why?.startsWith("schedule") ? "On now, it is its time. Urgent things are still told." : "On now. Urgent things are still told."
const speaking = {id: "speak", icon: "bell", name: "Speaking up", there: () => data.can("greet") || data.can("dnd") || data.can("dnd_spans"), view(ui) {
    const all = spans(), one = all[ui.span]
    if (one) return {head: back(["span", -1], "A quiet time"), acts: button(["remove span"], "Remove"),
        body: `<div class="grid pair times">${[["from", "From"], ["to", "To"]].map(([key, title]) => steps(title, esc(one[key]), ["time", key, -30], ["time", key, 30], [`${title}, earlier`, `${title}, later`])).join("")}</div>
            <div class="days">${Days.map(([n, letter, name]) => chip(["day", n], !one.days.length || one.days.includes(n), letter, `aria-label="${name}"`)).join("")}</div><div class="single">${toggle(["use span"], !one.off, "In use")}</div>`}
    const switches = (data.can("greet") ? toggle(["act", "greet", settings().greet ? "off" : "on"], settings().greet, "Greeting", "Greets who comes in; how far she goes is her mood’s.") : "") +
        (data.can("dnd") ? toggle(["act", "dnd", settings().dnd?.on ? "off" : "on"], settings().dnd?.on, "Do not disturb", quiet(settings().dnd)) : "")
    return {sub: "When she talks by herself", body: `<div class="grid pair">${switches}</div>` + (data.can("dnd_spans") ? `<div class="spans">${row("spans", all.map((at, n) =>
        `<button class="span snap" ${does("span", n)}><b>${esc(at.from)} – ${esc(at.to)}</b><span>${dayWords(at)}</span><span>${at.off ? "Off" : "In use"}</span></button>`).join("") +
        `<button class="span add snap" ${does("add span")}>${sign("plus")}Quiet time</button>`)}</div>` : "")}
}}
const keepSpans = all => {
    settings().dnd = {...settings().dnd, spans: all}        // seen at once; her event says it again
    return act("dnd_spans", JSON.stringify(all.map(({days, off: no, ...one}) => ({...one, ...(days.length ? {days} : {}), ...(no ? {off: true} : {})}))))
}
const moved = (at, by) => (([h, m]) => (h * 60 + m + by + 1440) % 1440)(at.split(":").map(Number))
const clock = at => `${String(Math.floor(at / 60)).padStart(2, "0")}:${String(at % 60).padStart(2, "0")}`

// ---- what her mood is made of
const two = at => at.toFixed(2)
export const Sliders = [["Character", 0, 1, .05, two], ["The hour", 0, 1, .05, two], ["Activity", 0, 1, .05, two], ["A mood holds", 15, 240, 15, at => `${at} min`], ["Mood swing", 0, .2, .01, two]]
const minutes = text => (at => at ? (+at[1] || 0) * 60 + (+at[2] || 0) : 0)(/^(?:(\d+)h)?(?:(\d+)m)?/.exec(String(text ?? "")))
const tuned = () => [...(settings().weights ?? [.45, .45, .1]), minutes(settings().min_stay) || 90, settings().advantage ?? .06]
export const slider = (what, title, min, max, step, value, words) => `<label class="sl"><span>${title}</span><b>${words}</b><input type="range" data-slides="${esc(JSON.stringify(what))}" min="${min}" max="${max}" step="${step}" value="${value}" style="--p: ${100 * (value - min) / (max - min || 1)}%" aria-label="${title}"></label>`
const temper = {id: "temper", icon: "mood", name: "Temperament", there: () => data.can("temperament"), view(ui) {
    const at = ui.tuned ?? tuned()
    return {sub: "What her mood is made of", acts: button(["her own tuning"], "Defaults") + button(["keep tuning"], "Save", "go", off(!ui.tuned)),
        body: `<div class="grid pair sliders">${[0, 3, 1, 4, 2].map(n => (([title, min, max, step, words]) => slider(["tune", n], title, min, max, step, at[n], words(at[n])))(Sliders[n])).join("")}
            <p class="inf">These choose her mood. It holds a while; a new one needs the swing’s margin to win.</p></div>`}
}}

// ---- how far her voice carries: decibels by the distance, as her own card has them (Live's nina-bubble-card): her least at 1 m and the distance
// calibration's, so many more at each doubling, twelve at most
const slope = () => data.prefs.bubble_slope || 6, least = () => data.prefs.bubble_offset || 0
export const Bubble = {
    low: .5,
    high: () => Math.max(1, Math.pow(2, (12 - least()) / slope())),
    clamp: at => Math.max(Bubble.low, Math.min(Bubble.high(), at)),
    gain: at => least() + slope() * Math.log2(at),
    points: () => (data.prefs.bubble_points ?? []).map(([at]) => at),
    now: ui => Bubble.clamp(ui.bubble ?? (data.prefs.bubble || 1)),
}
const knob = "<div id=\"knob\" role=\"slider\" tabindex=\"0\" aria-label=\"Sound bubble\"><svg viewBox=\"0 0 200 200\" aria-hidden=\"true\"></svg><div><strong></strong><span>carries</span></div></div>"
const bubble = {id: "bubble", icon: "bubble", name: "Sound bubble", there: () => data.can("bubble"), view(ui) {
    const points = Bubble.points().length
    if (ui.fit) return {head: back(["fit", 0], "Fit it to your seat"), acts: points && data.can("bubble_reset") ? button(["forget points"], `Forget ${points} point${points > 1 ? "s" : ""}`) : "",
        body: `<p class="inf">Set how far you sit, then make her louder or quieter: she asks each time.</p><div class="bub fit">${knob}<div class="grid keep">
            ${steps("You sit at", `${ui.fit.toFixed(1)} m`, ["fit", Math.max(.5, ui.fit - .1)], ["fit", Math.min(12, ui.fit + .1)], ["Nearer", "Farther"])}<div class="two words">
            ${data.can("quieter") ? button(["bubble by", "quieter"], "Quieter") : ""}${data.can("louder") ? button(["bubble by", "louder"], "Louder") : ""}</div>${button(["keep point"], "It is comfortable, keep it", "go")}</div></div>`}
    return {sub: "How far her voice and the music carry", body: `<div class="bub"><div class="plan"><svg id="plan" role="img" aria-label="The room, with the bubble about her"></svg><span id="gain"></span></div>${knob}<div class="side"><div class="two">
        ${data.can("quieter") ? button(["bubble by", "quieter"], "−", "", 'aria-label="Quieter"') : ""}${data.can("louder") ? button(["bubble by", "louder"], "+", "", 'aria-label="Louder"') : ""}</div>
        ${data.can("sample") ? button(["act", "sample", "ask"], `${sign("play")}Hear her`) : ""}${data.can("bubble_here") ? button(["fit", Bubble.points().at(-1) ?? 1.2], "Fit to seat") : ""}</div></div>`}
}}

// A person who is a plugin of the car, by its name; and whether that one is here now.
export const personOf = name => list().find(one => plugin(one) === name)
export const isHere = one => one.name === here()?.name

export const subjects = [who, hearing, speaking, temper, bubble]
// What a press does: a word of why not, or nothing. `ui` is what is open on the page.
export const actions = {
    pick: (ui, key) => { ui.pick = key },
    choose: async (ui, key, value) => { const why = await Choices[key]?.()?.take(value); if (!why) ui.pick = ""; return why },
    person: async (ui, name) => { ui.pick = ""; if (name !== here()?.name) return act("persona", name) },
    act: (ui, action, arg) => act(action, arg),
    prefer: (ui, key, value) => prefer({[key]: value}),
    "restart her": () => act("plugin_restart", ""),
    span: (ui, n) => { ui.span = n },
    "add span": ui => { const all = [...spans(), {from: "22:00", to: "07:00", days: []}]; ui.span = all.length - 1; return keepSpans(all) },
    "remove span": ui => { const all = spans(); all.splice(ui.span, 1); ui.span = -1; return keepSpans(all) },
    "use span": ui => { const all = spans(); all[ui.span].off = !all[ui.span].off; return keepSpans(all) },
    time: (ui, key, by) => {
        const all = spans(), one = all[ui.span], other = key === "from" ? one.to : one.from
        let at = clock(moved(one[key], by))
        if (at === other) at = clock(moved(at, by))     // it does not begin when it ends
        one[key] = at
        return keepSpans(all)
    },
    day: (ui, n) => {
        const all = spans(), one = all[ui.span], had = one.days.length ? one.days : [0, 1, 2, 3, 4, 5, 6], days = had.includes(n) ? had.filter(at => at !== n) : [...had, n].sort()
        if (!days.length) return "a time on no day: switch it off instead"
        one.days = days.length === 7 ? [] : days
        return keepSpans(all)
    },
    tune: (ui, n, value) => { ui.tuned = Object.assign(ui.tuned ?? tuned(), {[n]: value}) },
    "keep tuning": async ui => {
        const [a, b, c, holds, swing] = ui.tuned ?? tuned(), why = await act("temperament", JSON.stringify({weights: [a, b, c], min_stay: `${holds}m`, advantage: swing}))
        if (!why) { ui.tuned = null; await read() }
        return why
    },
    "her own tuning": async ui => { const why = await act("temperament", "{}"); if (!why) { ui.tuned = null; await read() } return why },
    // Let go, she keeps it, and asks as loud as that whether it is comfortable ("ask": her question, and not her last words again).
    bubble: async (ui, at) => { const why = await prefer({bubble: Math.round(at * 100) / 100}); ui.bubble = null; if (!why && data.can("sample")) act("sample", "ask"); return why },
    "bubble by": async (ui, way) => { const why = await act(way, "ask"); await read(); return why },
    // Opened, she asks at once: what is heard then is what is to be made louder or quieter.
    fit: (ui, at) => { const opened = !ui.fit && at; ui.fit = Math.round(at * 10) / 10; if (opened && data.can("sample")) act("sample", "ask") },
    "keep point": async ui => { const why = await act("bubble_here", ui.fit.toFixed(1)); if (!why) ui.fit = 0; await read(); return why },
    "forget points": async () => { const why = await act("bubble_reset"); await read(); return why },
}
