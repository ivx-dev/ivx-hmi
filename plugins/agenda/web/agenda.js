// What is coming: Nina Live's own card (live/, NOTICE) in the native Frame. It reads one event of her panel's, `view`, and here
// that is made of her node's state. Opened, it has three views too: her calendar, her to-do list and her notes, Live's own panels,
// over her node in the car (/-/nina.js). Which one is shown the top bar says, as ivx.view (IVX-HMI-BAR); the page has no buttons
// for them, and none to close them.
const full = ivx.kind === "full"
const OnHome = 3    // so many on Home; the line in the Frame's head has how many there are
const Panels = [   // as Live's page has them (nina-pages.js)
    {name: "calendar", title: "Calendar: her calendar, a week", icon: "mdi:calendar-month", card: ["nina-calendar-card", {}]},
    {name: "tasks", title: "Tasks: add, tick", icon: "mdi:checkbox-marked-circle-outline", card: ["nina-tasks-card", {}]},
    {name: "keep", title: "Keep: her notes, what she recalls", icon: "mdi:lightbulb-outline", card: ["nina-keep-card", {}]},
]
const day = at => new Date(at * 1000).toISOString()

const panel = new EventTarget(), hers = globalThis.__ninaTransport
const tell = what => panel.dispatchEvent(new MessageEvent("ev", {data: JSON.stringify(what)}))
function view() {
    const items = (ivx.state.coming ?? []).slice(0, full ? undefined : OnHome).map(c => ({
        kind: c.kind, text: c.what, at: c.at ? day(c.at) : "", end: c.end ? day(c.end) : "", all_day: c.allDay, live: c.kind === "timer",
    }))
    return {ev: "view", lines: items.length || full ? [{key: "coming.nina", text: "", items}] : []}
}
// A panel that asked to read waits for an event and does not look at the answer. So a "no" comes as the event it waits for, with
// one sentence; any other "no" fails, which the panels say themselves.
const Reads = {calendar_read: "calendar", tasks_read: "tasks", notes_read: "notes"}
function whyNot(what) {
    if (!ivx.available) return "Nina does not answer."
    if (what === "notes") return "Her notes cannot be read in this car yet."
    if (ivx.state.account === "notSignedIn") return what === "calendar" ? "No calendar is signed in." : "No task list is signed in."
    return what === "calendar" ? "The calendar does not answer." : "The task list does not answer."
}
// What she does not do in a car (a tick, an event added) her panels say in the place of their list, and it would stay away
// until they are opened anew: read again when the sentence has been read.
const Writes = {calendar_add: "calendar", task_add: "tasks", task_done: "tasks", note_add: "notes", note_remove: "notes"}
let wrote = ""          // the panel whose write waits for its event
function readAgain() {
    wrote = ""
    setTimeout(() => hers.stream().dispatchEvent(new Event("up")), 4000)
}
globalThis.__ninaTransport = {
    stream: () => panel,
    async call(_, path, body) {
        if (path === "/api/state") return {facts: {view: view()}}
        const write = path === "/api/do" && Writes[body?.action]
        if (write) wrote = write
        const answer = await hers.call("", path, body).catch(failed => ({error: failed.message}))
        if (!answer.error) return answer
        if (write) readAgain()
        const what = path === "/api/do" && Reads[body?.action]
        // Her own sentence in the place of the card's "could not be ticked"; the calendar says it itself.
        if (["tasks", "notes"].includes(write) && /^[A-Z].*\.$/.test(answer.error)) return tell({ev: write, error: answer.error}), {}
        if (!what) throw new Error(answer.error)
        tell({...JSON.parse(body.arg), ev: what, error: whyNot(what)})
        return {}
    },
    socket: () => { throw new Error("no sound here") },
}
hers.stream().addEventListener("ev", event => {
    const {ev, error} = JSON.parse(event.data)
    if (ev === wrote) error ? readAgain() : wrote = ""
    panel.dispatchEvent(new MessageEvent("ev", {data: event.data}))
})
// The calendar keeps which view was chosen in the browser's storage, and a page in the car has none: here for as long as the page lives.
const kept = new Map()
Object.defineProperty(globalThis, "localStorage", {value: {getItem: name => kept.get(name) ?? null, setItem: (name, what) => kept.set(name, String(what))}})

const sheet = text => { const s = new CSSStyleSheet(); s.replaceSync(text); return s }
const dress = (card, ours) => { card.shadowRoot.adoptedStyleSheets = [...card.shadowRoot.adoptedStyleSheets, ours] }

const {dress: inPalette} = await import("./live-look.js"), {sheet: herSheet} = await import("./live/nina-ui.js")
inPalette(herSheet)     // Live's cards in the car's palettes, day and night
if (full) {
    await import("./live/nina-icons.js")
    await import("./live/nina-panels.js")
    const {HOUR} = await import("./live/nina-calendar.js")     // the height of one, whose lines are drawn anew
    // For a finger; no way out of the car, and none back to the list: that is the top bar's; and what is typed into, only while it is parked.
    const ours = sheet(`a.open { display: none !important } .head button.close { display: none !important }
        .item .tick, .item .remove { width: 40px; height: 40px } .item { min-height: 48px }
        /* One picture, the page's (IVI Core's Frame): the panel brings none and has no ground of its own. Its rows are the list's: on one each. */
        .bg { display: none !important } :host(:not(nina-calendar-card)) ha-card { padding: 4px 0 0 !important } ha-card { background: transparent !important } .empty, .note { text-shadow: 0 1px 3px var(--ivx-shadow), 0 0 8px var(--ivx-shadow) !important }
        .list { display: grid; gap: 4px } .notes { gap: 8px }
        .item { box-sizing: border-box; align-items: center; padding: 4px 14px; border: 0 !important; border-radius: 10px; background: color-mix(in srgb, var(--ivx-bg) 70%, transparent) !important;
                --ivx-text: var(--live-text); --ivx-muted: var(--live-muted); --ivx-shadow: var(--live-shadow); color: var(--ivx-text) !important }
        .notes .item { align-items: stretch; padding: 10px 14px } .note { margin-bottom: 8px } .item .tick { border-color: var(--ivx-text) } .item .remove { background: var(--ivx-surface); color: var(--ivx-text) }
        :host(:not([parked])) :is(.gc-foot, .gc-form, input) { display: none !important }
        ha-card { min-height: 100vh; box-sizing: border-box }
        /* the calendar is wide and the screen low: no head of its own */
        :host(nina-calendar-card) ha-card { padding: 0 } :host(nina-calendar-card) .content { margin: 0 } .gc { height: 100vh } .gc * { text-shadow: none !important }
        :host(nina-calendar-card) .head { display: none !important }
        .gc-box .gc-num { height: 18px } .gc-dd { width: 30px; height: 30px; font-size: 18px } .gc-dh { padding-top: 4px } .gc-nav { width: 44px; height: 44px } .gc-today, .gc-mode select { height: 44px }
        /* The calendar is a sheet of paper on the picture, in the palette of the mode: by night a dark one. What is an event, and the
           line of now, keep Live's colours: they carry their own words, or none. */
        .gc { --ivx-text: var(--live-text); --ivx-muted: var(--live-muted); background: var(--ivx-surface); color: var(--ivx-text); border-radius: 14px }
        .gc-sheet, .gc-grid > .gc-gut { background: var(--ivx-bg) } .gc-sheet { border-radius: 10px }
        .gc-nav, .gc-dd, .gc-num, .gc-more, .gc-dh.today .gc-dn, .gc-sd.today .gc-sl { color: var(--ivx-text) }
        .gc-dn, .gc-h, .gc-sl, .gc-empty, .gc-until { color: var(--ivx-muted) }
        .gc-dh.today .gc-dd, .gc-num.today, .gc-sd.today .gc-num { background: var(--ivx-accent); color: var(--ivx-accent-text) }
        .gc-alls, .gc-ad, .gc-scroll, .gc-col, .gc-box, .gc-sd { border-color: var(--ivx-line) }
        .gc-grid { background: repeating-linear-gradient(to bottom, transparent 0 ${HOUR - 1}px, var(--ivx-line) ${HOUR - 1}px ${HOUR}px) }
        .gc-ev { box-shadow: 0 0 0 1px var(--ivx-bg) }
        .gc-today, .gc-mode select { border-color: var(--ivx-muted); background-color: var(--ivx-bg); color: var(--ivx-text) }
        .gc-mode select { appearance: none; padding-right: 32px; background-repeat: no-repeat !important }     /* the arrow of live-look.js, once */
        .gc-add, .gc-save { background: var(--ivx-accent); color: var(--ivx-accent-text) }
        .gc-form, .gc-detail { background: var(--ivx-bg); border: 1px solid var(--ivx-muted); color: var(--ivx-text) } .gc-x, .gc-cancel, .gc-link { background: none; color: var(--ivx-text) }
        .gc-dwhen, .gc-dwhere { color: var(--ivx-text) }`)
    for (const {card: [name]} of Panels) {
        const made = customElements.get(name).prototype, setConfig = made.setConfig
        made.setConfig = function (config) {
            setConfig.call(this, config)
            dress(this, ours)
            const park = () => {
                if (!ivx.typing) this.shadowRoot.querySelector(".gc-form")?.remove()
                this.toggleAttribute("parked", ivx.typing)
            }
            const again = () => name === "nina-calendar-card" ? this.read() : this.read(name === "nina-tasks-card" ? this.list : this.words)
            const heard = () => this.isConnected ? park() : (ivx.removeEventListener("state", heard), hers.stream().removeEventListener("up", again))
            ivx.addEventListener("state", heard)
            hers.stream().addEventListener("up", again)     // she is there again, or something of hers was missed
            park()
        }
    }
}
await import("./live/nina-domain-card.js")
const card = document.createElement("nina-domain-card")
card.setConfig({bare: true, scene: "agenda", view: "^coming\\.nina$", empty: full ? "Nothing coming in the next two days." : ""})
// Its head is the Frame's; and rows for a car's screen.
dress(card, sheet(`.head { display: none !important } .content { margin: 0 } .vl.coming { font-size: 1.15em } .vl.coming li { padding: 10px 14px }
    .vl { text-shadow: 0 1px 3px var(--ivx-shadow), 0 0 8px var(--ivx-shadow) !important }`))
const account = document.createElement("p")    // whose calendar it is not; in the card, where the words are those on a picture
card.append(account)
card.shadowRoot.querySelector("ha-card").append(document.createElement("slot"))
// Opened, the words stand on the picture that IVI Core's Frame shows behind the page. Live's sheets know that by the card's own picture: an empty one, never seen.
if (full) card.shadowRoot.querySelector(".bg").append(document.createElement("img"))
document.querySelector("main").append(card)

function show() {
    const s = ivx.state, count = (s.coming?.length ?? 0) + (s.more ?? 0)
    const trouble = {notSignedIn: "no calendar signed in", unreachable: "the calendar does not answer"}[s.account] ?? ""
    const coming = count ? `${count} coming` : trouble ? "" : "nothing coming"
    ivx.look({line: (!full && coming ? [coming] : [coming, trouble]).filter(w => w).join(" · ")})   // half a row on Home: one of the two
    account.textContent = !full ? "" : ({
        notSignedIn: "Without a calendar, only timers and routines are listed.",
        unreachable: "The calendar does not answer. Its events may be old.",
    })[s.account] ?? ""
    tell(view())
}
ivx.addEventListener("state", show)
if (ivx.state.coming) show()    // it came while the card was loading

// The view the top bar chose (ivx.view): Live's own panel for it over the whole page, as its button on Live's page opened it; none: the list.
const Views = {calendar: "calendar", todo: "tasks", notes: "keep"}
let open = "", closing = null
async function toView() {
    const want = full ? Views[ivx.view] ?? "" : ""
    if (want === open) return
    open = want
    const close = closing
    closing = null
    if (close) (await close)()
    const panel = Panels.find(p => p.name === want)
    if (!panel) return
    const {expand} = await import("./live/nina-ui.js")
    if (open === want) closing = expand(panel.card[0], {...panel.card[1], expanded: true})     // not another meanwhile
}
ivx.addEventListener("state", toView)
toView()        // it was told while the page was loading
