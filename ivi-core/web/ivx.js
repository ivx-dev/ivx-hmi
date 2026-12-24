// What a plugin's page has of its plugin: <script src="/-/ivx.js"></script>, before its own scripts.
//
//   ivx.state, .available, .link      as a QML panel's `model` (ivi-core/NodeModel.h); the event "state" at each change
//   ivx.call(operation, arguments)    a promise of the answer; it fails when nobody knows whether it was done
//   ivx.look({line, standIn})         the line under the title, and whether it is not the car's own
//   ivx.kind                          card or full
"use strict"
globalThis.ivx = new class extends EventTarget {
    state = {}
    available = false
    link = "connecting"
    kind = new URLSearchParams(location.search).get("kind")
    #look = {line: "", standIn: false, height: 0}

    async #post(path, body) {
        const answer = await fetch("/-/" + path, {method: "POST", body: JSON.stringify(body)})
        return answer.json()
    }
    async call(operation, given = {}) {
        const {came, answer} = await this.#post("call", {operation, arguments: given})
        if (!came) throw new Error("no answer")
        return answer
    }
    look(what) {
        const next = {...this.#look, ...what}
        if (JSON.stringify(next) === JSON.stringify(this.#look)) return
        this.#look = next
        this.#post("look", next)
    }
    told(what) {   // IVI Core's
        Object.assign(this, what)
        this.dispatchEvent(new Event("state"))
    }
    constructor() {
        super()
        addEventListener("DOMContentLoaded", () => {
            new ResizeObserver(() => this.look({height: Math.ceil(document.body.getBoundingClientRect().height)})).observe(document.body)
        })
        addEventListener("load", () => this.#post("ready", {}))
    }
}
