// Her routines: Nina Live's own card (live/, NOTICE) in the native Frame. It reads one event of her panel's, `view`, and here
// that is made of her node's state; a press on it, her panel's `routine` action, is her node's Press.
const panel = new EventTarget()
function view() {
    const items = (ivx.state.routines ?? []).map(r => ({
        id: r.id, name: r.name, when: r.when, text: r.what, on: r.on, last: r.last ? new Date(r.last * 1000).toISOString() : "",
    }))
    return {ev: "view", lines: items.length ? [{key: "routines.nina", text: "", items}] : []}
}
// `on ID`, `off ID` or `forget ID`. What came of it comes as her state; not done: her sentence, for the row.
async function press(arg) {
    const [, press, id] = /^(on|off|forget) (.+)$/.exec(arg) ?? []
    const answer = await ivx.call("press", {press, id}).catch(() => ({why: "Nina does not answer."}))
    return answer.done ? {} : {error: answer.why || "It was not done."}
}
globalThis.__ninaTransport = {
    stream: () => panel,
    call: async (_, path, body) => path === "/api/state" ? {facts: {view: view()}}
        : path === "/api/do" && body?.action === "routine" ? press(body.arg) : {error: "not in this car"},
    socket: () => { throw new Error("no sound here") },
}

await import("./live/nina-domain-card.js")
const {dress} = await import("./live-look.js"), {sheet: hers} = await import("./live/nina-ui.js")
dress(hers)     // Live's cards in the car's palettes, day and night
const card = document.createElement("nina-domain-card")
card.setConfig({bare: true, scene: "routines", view: "^routines\\.", empty: "Ask {who} for one: “every weekday at half past seven heat the cabin to 22 degrees”."})
const ours = new CSSStyleSheet()    // its count is in the Frame's line; and rows for a car's screen, their words whole, buttons for a finger
ours.replaceSync(`.head { display: none !important } .content { margin: 0 } .vl.routines li { font-size: 1.15em; padding: 8px 14px }
    .vl.routines .w { white-space: normal } .vl.routines button { min-width: 64px; min-height: 44px }`)
card.shadowRoot.adoptedStyleSheets = [...card.shadowRoot.adoptedStyleSheets, ours]
const more = document.createElement("p")    // how to have another; and those that the list does not hold
document.querySelector("main").append(card, more)

function show() {
    const kept = ivx.state.routines ?? [], on = kept.filter(r => r.on).length, beyond = ivx.state.more ?? 0
    ivx.look({line: beyond ? `${kept.length + beyond} kept` : kept.length ? `${on} on of ${kept.length}` : "none kept"})
    more.textContent = [beyond && `And ${beyond} more: ask Nina which.`, kept.length && "They run only while the car is on. For another, or a change, ask Nina: “every weekday at half past seven heat the cabin to 22 degrees”."]
        .filter(Boolean).join(" ")
    panel.dispatchEvent(new MessageEvent("ev", {data: JSON.stringify(view())}))
}
ivx.addEventListener("state", show)
if (ivx.state.routines) show()    // it came while the card was loading
