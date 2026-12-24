// What is coming: Nina Live's own card (live/, NOTICE) in the native Frame. It reads one event of her panel's, `view`, and here
// that is made of her node's state. Nothing on it is pressed, as on Live's.
const full = ivx.kind === "full"
const OnHome = 3    // so many on Home; the line in the Frame's head has how many there are
const day = at => new Date(at * 1000).toISOString()

const panel = new EventTarget()
function view() {
    const items = (ivx.state.coming ?? []).slice(0, full ? undefined : OnHome).map(c => ({
        kind: c.kind, text: c.what, at: c.at ? day(c.at) : "", end: c.end ? day(c.end) : "", all_day: c.allDay, live: c.kind === "timer",
    }))
    return {ev: "view", lines: items.length || full ? [{key: "coming.nina", text: "", items}] : []}
}
globalThis.__ninaTransport = {
    stream: () => panel,
    call: async (_, path) => path === "/api/state" ? {facts: {view: view()}} : {error: "not in this car"},
    socket: () => { throw new Error("no sound here") },
}

await import("./live/nina-domain-card.js")
const card = document.createElement("nina-domain-card")
card.setConfig({bare: true, scene: "agenda", view: "^coming\\.nina$", empty: full ? "Nothing coming in the next two days." : ""})
const ours = new CSSStyleSheet()    // its head is the Frame's; and rows for a car's screen
ours.replaceSync(".head { display: none !important } .content { margin: 0 } .vl.coming { font-size: 1.15em } .vl.coming li { padding: 10px 14px }")
card.shadowRoot.adoptedStyleSheets = [...card.shadowRoot.adoptedStyleSheets, ours]
const account = document.createElement("p")    // whose calendar it is not
document.querySelector("main").append(card, account)

function show() {
    const s = ivx.state, count = (s.coming?.length ?? 0) + (s.more ?? 0)
    const trouble = {notSignedIn: "no calendar signed in", unreachable: "the calendar does not answer"}[s.account] ?? ""
    ivx.look({line: [count ? `${count} coming` : trouble ? "" : "nothing coming", trouble].filter(w => w).join(" · ")})
    account.textContent = !full ? "" : ({
        notSignedIn: "Without a calendar, only timers and routines are listed.",
        unreachable: "The calendar does not answer. Its events may be old.",
    })[s.account] ?? ""
    panel.dispatchEvent(new MessageEvent("ev", {data: JSON.stringify(view())}))
}
ivx.addEventListener("state", show)
if (ivx.state.coming) show()    // it came while the card was loading
