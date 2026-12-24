// For a card that Nina serves: how the pages of Nina Live reach her panel (nina-kiosk nina-port.js, "A transport is").
// <script src="/-/nina.js"></script> after ivx.js and before her modules. What a page asks goes to her node in the car by its
// path, as JSON, and what her panel tells comes back as its events; nobody between reads either.
"use strict"
globalThis.__ninaTransport = (() => {
    const stream = new EventTarget()
    let up = false
    ivx.addEventListener("state", () => {
        if (ivx.available === up) return
        up = ivx.available
        stream.dispatchEvent(new Event(up ? "up" : "down"))
    })
    ivx.addEventListener("heard", ({detail: {name, data}}) => {
        stream.dispatchEvent(name === "up" ? new Event("up") : new MessageEvent(name, {data}))
    })
    return {
        stream: () => stream,
        async call(_, path, body) {
            const {status, body: text = ""} = await ivx.call("page", {path, body: body === undefined ? "" : JSON.stringify(body)})
            let answer = null
            try { answer = JSON.parse(text) } catch { /* said below */ }
            if (status === 200 && answer !== null) return answer
            return {error: answer?.error || text || ({404: "not in a car", 413: "too long for the car"})[status] || "error " + status}
        },
        socket() { throw new Error("no sound of hers through a page") },
    }
})()
