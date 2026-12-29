// The car's settings page: the subjects of a group on the left, the one that is open beside them. The groups are the menu of the top bar's Settings (view.menu in
// plugin.yaml, ivx.view); a window without one, as Nina Qt on a desktop, has all subjects in one column. The look is settings.html's, what is known and asked
// data.js's, each group's subjects hers.js's, plugins.js's and system.js's. A subject is {id, icon, name, there(), view(ui)}, its view {head or sub, acts, body} in
// HTML, and what a press does an action by its name (parts.js, `does`). Drawn anew only where the words are other than before, and never under a finger.
import {data, freshen} from "./data.js"
import {does, esc, sign, warning} from "./parts.js"
import * as hers from "./hers.js"
import * as plugins from "./plugins.js"
import * as system from "./system.js"

const Groups = {nina: [...hers.subjects, plugins.google], plugins: plugins.subjects, system: system.subjects}
const Actions = {...hers.actions, ...plugins.actions, ...system.actions}
const at = id => document.getElementById(id)
const side = at("subjects"), card = at("card")

// What is open. `closed` is all of it but the subject; `typed` is what stands in the fields for text, by their names.
const closed = () => ({open: "", sources: false, pick: "", span: -1, fit: 0, sure: "", said: null, tuned: null, bubble: null, why: ""})
const ui = {...closed(), subject: {}, typed: {}, draw: () => draw()}
const group = () => Groups[ivx.view] ? ivx.view : ""
const subjects = () => (group() ? Groups[group()] : Object.values(Groups).flat()).filter(one => one.there())
// Which is open: the one asked for, else the first; of the plugins those of the car, for they are what is there.
function current() {
    const all = subjects(), asked = all.find(one => one.id === ui.subject[group()])
    return asked ?? (group() === "plugins" ? all.find(one => one.id === "car") : null) ?? all[0]
}
function open(id, more = {}) {
    Object.assign(ui, closed(), more)
    ui.subject[group()] = id
    draw()
}

// ---- drawing
let held = false, late = false, was = {side: "", card: "", place: ""}
const field = () => document.activeElement?.matches?.("input.text") ? document.activeElement : null
function put(where, html) {
    const focus = where.contains(document.activeElement) ? document.activeElement.dataset.does : null
    where.innerHTML = html
    if (focus) [...where.querySelectorAll("[data-does]")].find(one => one.dataset.does === focus)?.focus({preventScroll: true})
}
function draw() {
    if (held || field()) return void (late = true)      // the press, or what is typed, would be gone with its button
    late = false
    const all = subjects(), one = current()
    const list = all.map(it => `<button ${does("subject", it.id)} aria-pressed="${it === one}" aria-label="${it.name}">${sign(it.icon)}<span>${it.name}</span></button>`).join("")
    if (list !== was.side) {
        put(side, was.side = list)
        side.querySelector("[aria-pressed=true]")?.scrollIntoView({block: "nearest"})
    }
    // Until she has answered there is nothing of hers to show, and it is said after a while (data.js reads again).
    const it = one ? one.view(ui) : {body: `<p class="said" role="status">${group() === "nina" || !group() ? "Waiting for Nina…" : "Looking what the car has…"}</p>`}
    const name = one ? `<h2 class="name">${one.name}</h2>` : "", head = it.head ?? (it.sub !== undefined || it.acts ? `${name}<span class="sub ${it.age ? "age" : ""}">${it.sub ?? ""}</span>` : "")
    const html = (head || it.acts ? `<div class="head">${head}<span class="acts">${it.acts ?? ""}</span></div>` : "") + `<div class="body">${it.body}${ui.why ? warning(esc(ui.why)) : ""}</div>` +
        `<span class="hint u" aria-hidden="true"></span>`
    if (html !== was.card) {
        const place = [group(), one?.id, ui.open, ui.sources, ui.pick, ui.span, !!ui.fit].join(), rows = {}, body = card.querySelector(".body")?.scrollTop ?? 0
        for (const row of card.querySelectorAll("[data-row]")) rows[row.dataset.row] = row.scrollLeft
        put(card, was.card = html)
        for (const row of card.querySelectorAll("[data-row]")) if (rows[row.dataset.row]) row.scrollTo({left: rows[row.dataset.row], behavior: "instant"})
        for (const text of card.querySelectorAll("input.text")) text.value = ui.typed[text.dataset.text] ?? text.value
        if (place === was.place) card.querySelector(".body").scrollTop = body
        was.place = place
    }
    if (plugins.listed(one?.id) && !document.hidden && listed !== one.id) freshen()
    listed = data.shop.there ? one?.id : ""
    drawBubble()
    more()
}
let listed = ""
setInterval(() => { if (!document.hidden && plugins.listed(listed)) draw() }, 60000)     // "Checked 4 min ago"
document.addEventListener("visibilitychange", () => { if (!document.hidden) { listed = ""; draw() } })
data.addEventListener("change", draw)
ivx.addEventListener("state", () => {
    if (ivx.view === wanted) ivx.look({view: wanted = ""})
    else if (group() !== drawn) Object.assign(ui, closed())
    drawn = group()
    draw()
})
let drawn = group(), wanted = ""

// To a subject, in whichever group it is.
function go(to, subject) {
    if (group() && group() !== to) ivx.look({view: wanted = to})
    Object.assign(ui, closed())
    ui.subject[to] = ui.subject[""] = subject
}
// ---- the way to a plugin's settings, by its name: from its tile, from a press elsewhere in the car, and from its own page back to them
function point(name, tries = 50) {
    const [to, subject] = plugins.placeOf(name)
    if (!data.sets[name] && !data.car.some(one => one.name === name) && tries) return void setTimeout(point, 100, name, tries - 1)       // the page is still being made
    if (!subject) return
    go(to, subject)
    ui.open = name
    if (!wanted) draw()
}
ivx.addEventListener("point", ({detail: {name}}) => point(name))

// ---- a press
async function press([what, ...given]) {
    if (what === "subject") return open(given[0])
    if (what === "go") { go(...given); return void (wanted || draw()) }
    if (what !== "change" && what !== "sure") ui.sure = ""
    ui.why = ""
    ui.bubble = what === "bubble" ? given[0] : null
    const place = was.place, answer = Actions[what]?.(ui, ...given)
    draw()
    const why = await answer
    if (typeof why === "string" && place === was.place) ui.why = why && why.charAt(0).toUpperCase() + why.slice(1)
    draw()
}
document.addEventListener("click", ({target}) => {
    const one = target.closest?.("[data-does]")
    if (!one || one.disabled) return
    const what = JSON.parse(one.dataset.does)
    if (what[0] === "step") return void step(one.parentElement.querySelector(".row"), what[1])
    field()?.blur()
    letGo()
    press(what)
})
// A picture that does not load is taken away: what it lies over stands for it.
document.addEventListener("error", ({target}) => { if (target.localName === "img") target.remove() }, true)
// Under a finger nothing is drawn anew: its click would find another button there.
let freed = 0
const letGo = () => { clearTimeout(freed); held = false; if (late) draw() }
document.addEventListener("pointerdown", () => { clearTimeout(freed); held = true }, true)
for (const end of ["pointerup", "pointercancel"]) document.addEventListener(end, () => { clearTimeout(freed); freed = setTimeout(letGo, 60) }, true)

// ---- sliders, and the sound bubble's knob
document.addEventListener("input", ({target}) => {
    if (target.dataset.text) return void (ui.typed[target.dataset.text] = target.value)
    if (!target.dataset.slides) return
    const what = JSON.parse(target.dataset.slides), value = +target.value
    target.style.setProperty("--p", `${100 * (value - target.min) / (target.max - target.min)}%`)
    target.previousElementSibling.textContent = what[0] === "tune" ? hers.Sliders[what[1]][4](value) : value
    if (what[0] !== "tune") return
    Actions.tune(ui, what[1], value)
    for (const one of card.querySelectorAll(".head .go")) one.disabled = false      // Save; the rest is as it is drawn
})
document.addEventListener("change", ({target}) => {
    if (target.dataset.slides && !target.dataset.slides.startsWith('["tune"')) press([...JSON.parse(target.dataset.slides), +target.value])
})
const {Bubble} = hers
const angle = metres => -135 + 270 * Math.log2(metres / Bubble.low) / Math.log2(Bubble.high() / Bubble.low)
const polar = (r, a) => [100 + r * Math.sin(a * Math.PI / 180), 100 - r * Math.cos(a * Math.PI / 180)]
const arc = (r, from, to) => `M${polar(r, from)}A${r} ${r} 0 ${to - from > 180 ? 1 : 0} 1 ${polar(r, to)}`
function drawBubble() {
    const knob = at("knob")
    if (!knob) return
    const now = Bubble.now(ui), high = Bubble.high(), a = angle(now)
    const ticks = [.5, 1, 2, 4, 8].filter(b => b <= high + .01).map(b => `M${polar(97, angle(b))}L${polar(90, angle(b))}`).join("")
    knob.firstElementChild.innerHTML = `<path d="${ticks}" stroke="var(--ivx-text)" stroke-width="3"/><g fill="none" stroke-width="15" stroke-linecap="round"><path d="${arc(78, -135, 135)}" stroke="var(--ivx-bg)"/>
        <path d="${arc(78, -135, Math.max(a, -134.9))}" stroke="var(--ivx-accent)"/></g><circle cx="100" cy="100" r="62" fill="var(--ivx-bg)"/><circle cx="${polar(78, a)[0]}" cy="${polar(78, a)[1]}" r="13" fill="var(--ivx-text)" stroke="var(--ivx-surface)" stroke-width="4"/>`
    knob.querySelector("strong").textContent = `${now.toFixed(1)} m`
    for (const [key, value] of [["min", Bubble.low], ["max", high.toFixed(1)], ["now", now.toFixed(1)], ["text", `${now.toFixed(1)} metres`]]) knob.setAttribute(`aria-value${key}`, value)
    const plan = at("plan")
    if (!plan?.clientWidth) return
    const gain = Bubble.gain(now), least = Bubble.gain(1), unit = parseFloat(getComputedStyle(document.documentElement).fontSize) / 10
    at("gain").textContent = `${gain < least ? "−" : "+"}${Math.abs(gain - least).toFixed(1)} dB above least`
    // The room from her on: five metres, or as many as her limit needs, at the same measure both ways.
    const w = plan.clientWidth / unit, h = plan.clientHeight / unit, m = w / Math.max(5.2, high + 1.2), y = h / 2, x = .25 * m
    const you = Bubble.points().at(-1) ?? 1.2       // where it was last fitted to a seat, else where fitting it begins
    plan.setAttribute("viewBox", `0 0 ${w} ${h}`)
    plan.innerHTML = Array.from({length: Math.floor(w / m)}, (_, n) => `<path d="M${(n + 1) * m} 0V${h}" stroke="var(--edge)"/>`).join("") +
        `<circle cx="${x}" cy="${y}" r="${high * m}" fill="none" stroke="var(--ivx-muted)" stroke-width="2" stroke-dasharray="7 6"/>
        <circle cx="${x}" cy="${y}" r="${now * m}" fill="var(--ivx-accent)" fill-opacity=".22" stroke="var(--ivx-accent)" stroke-width="3"/><rect x="${x - 6}" y="${y - 14}" width="10" height="28" rx="3" fill="var(--ivx-accent)"/>` +
        Bubble.points().map((d, n) => `<circle cx="${x + d * m * Math.cos((n % 5 - 2) * .3)}" cy="${y + d * m * Math.sin((n % 5 - 2) * .3)}" r="5" fill="var(--ivx-text)"/>`).join("") +
        `<circle cx="${x + you * m}" cy="${y}" r="7" fill="var(--ivx-link)"/><text x="${x + you * m}" y="${y + 27}" text-anchor="middle" fill="var(--ivx-text)">You</text>` +
        `<text x="${w - 8}" y="${h - 10}" text-anchor="end" fill="var(--ivx-text)" stroke="var(--ivx-bg)" stroke-width="8" paint-order="stroke" style="font-size: 18px">limit ${high.toFixed(high < 10 ? 1 : 0).replace(/\.0$/, "")} m</text>`
}
let turning = null
const setBubble = metres => { ui.bubble = Bubble.clamp(metres); drawBubble() }
document.addEventListener("pointerdown", event => {
    const knob = event.target.closest?.("#knob")
    if (!knob) return
    knob.setPointerCapture(event.pointerId)
    const box = knob.getBoundingClientRect(), of = ({clientX, clientY}) => Math.atan2(clientX - box.left - box.width / 2, box.top + box.height / 2 - clientY) * 180 / Math.PI
    turning = {of, was: of(event), at: angle(Bubble.now(ui)), moved: false}
})
document.addEventListener("pointermove", event => {
    if (!turning) return
    const by = (d => d - 360 * Math.round(d / 360))(turning.of(event) - turning.was)
    turning.was += by
    turning.at = Math.min(135, Math.max(-135, turning.at + by))
    turning.moved ||= Math.abs(by) > 0
    setBubble(Bubble.low * (Bubble.high() / Bubble.low) ** ((turning.at + 135) / 270))
})
const loose = () => { const {moved} = turning ?? {}; turning = null; if (moved) press(["bubble", ui.bubble]) }
document.addEventListener("pointerup", loose)
document.addEventListener("pointercancel", () => { if (turning) { turning = null; ui.bubble = null; late = true } })
document.addEventListener("keydown", event => {
    if (event.key === "Enter" && event.target.matches("input.text")) return void event.target.parentElement.querySelector(".go")?.click()
    const by = event.target.id === "knob" && {ArrowUp: .1, ArrowRight: .1, ArrowDown: -.1, ArrowLeft: -.1}[event.key]
    if (!by) return
    event.preventDefault()
    press(["bubble", Bubble.clamp(Bubble.now(ui) + by)])
})

// ---- typing: the keys take the lower half of the screen, so the field stands alone at the top while it has the focus (settings.html, data-typing)
let typing = 0
document.addEventListener("focusin", ({target}) => {
    if (!target.matches("input.text") || !ivx.typing) return
    clearTimeout(typing)
    for (const one of card.querySelectorAll(".typed, .stays")) one.classList.remove("typed", "stays")
    for (let one = target; one && !one.matches(".body"); one = one.parentElement) one.classList.add("typed")
    for (const one of [target.parentElement.previousElementSibling, ...target.parentElement.children]) one?.classList.add("stays")      // its words and its button
    card.dataset.typing = ""
    card.querySelector(".body").scrollTop = 0
})
document.addEventListener("focusout", ({target}) => {
    if (!target.matches("input.text")) return
    clearTimeout(typing)
    typing = setTimeout(function rest() {
        if (field()) return
        if (held) return void (typing = setTimeout(rest, 100))
        delete card.dataset.typing
        if (late) draw()
        else more()
    }, 300)
})

// ---- along a row, and what the car's right dial does: along the row that is open or down the page, and past its end to the next subject
const Slack = 4
const room = row => row.scrollWidth - row.clientWidth
const places = row => {
    const left = row.getBoundingClientRect().left, inset = parseFloat(getComputedStyle(row).scrollPaddingLeft) || 0, max = room(row)
    return [...new Set([0, ...[...row.querySelectorAll(".snap")].map(one => Math.round(one.getBoundingClientRect().left - left + row.scrollLeft - inset)), max].map(to => Math.min(max, Math.max(0, to))))].sort((a, b) => a - b)
}
function step(row, by) {
    const now = row.going && performance.now() < row.until ? row.going.to : row.scrollLeft, all = places(row)
    const to = by > 0 ? all.find(one => one > now + Slack) : all.reverse().find(one => one < now - Slack)
    if (to === undefined) return false
    row.going = {to}
    row.until = performance.now() + 500
    row.scrollTo({left: to, behavior: matchMedia("(prefers-reduced-motion: reduce)").matches ? "instant" : "smooth"})
    return true
}
function turn(by) {
    const row = [...card.querySelectorAll(".row")].find(one => room(one) > Slack), body = card.querySelector(".body")
    if (row && step(row, by)) return
    if (body && (by > 0 ? body.scrollTop < body.scrollHeight - body.clientHeight - Slack : body.scrollTop > Slack)) return body.scrollBy({top: by * 96})
    const all = subjects(), next = all[all.indexOf(current()) + by]
    if (next) open(next.id)
}
ivx.addEventListener("dial", ({detail: {dial, by}}) => {
    if ((dial === "right" || dial === "in") && by) turn(by)
    more()
})
// Where there is more: a sign at that edge, and the shell knows whether the dial has somewhere to go.
function more() {
    const mark = (of, name, yes) => of?.querySelector(`:scope > .${name}`)?.classList.toggle("more", yes)
    for (const row of card.querySelectorAll(".row")) {
        mark(row.parentElement, "l", row.scrollLeft > Slack)
        mark(row.parentElement, "n", row.scrollLeft < room(row) - Slack)
    }
    const under = one => one ? one.scrollHeight - one.clientHeight - one.scrollTop > Slack : false, body = card.querySelector(".body")
    mark(card, "u", under(body))
    mark(side.parentElement, "t", side.scrollTop > Slack)
    mark(side.parentElement, "u", under(side))
    const all = subjects(), n = all.indexOf(current()), rows = [...card.querySelectorAll(".row")]
    ivx.look({rest: [+(n > 0 || rows.some(row => row.scrollLeft > Slack) || (body?.scrollTop ?? 0) > Slack), +(n < all.length - 1 || rows.some(row => row.scrollLeft < room(row) - Slack) || under(body))]})
}
document.addEventListener("scroll", more, {capture: true, passive: true})
// A wheel is turned, a row lies: it goes along it.
let wheeled = 0
document.addEventListener("wheel", event => {
    const row = event.target.closest?.(".row")
    if (!row || event.ctrlKey || Math.abs(event.deltaX) > Math.abs(event.deltaY) || room(row) <= Slack) return
    event.preventDefault()
    if (performance.now() - wheeled < 200) return
    wheeled = performance.now()
    step(row, Math.sign(event.deltaY))
}, {passive: false})
new ResizeObserver(() => { drawBubble(); more() }).observe(card)

system.begin(draw)
draw()
