// What a plugin's page has of its plugin: <script src="/-/ivx.js"></script>, before its own scripts.
//
//   ivx.state, .available, .link      as a QML panel's `model` (ivi-core/NodeModel.h); the event "state" at each change
//   ivx.typing                        text may be typed: the car is known to be parked. Else no field for text keeps the focus,
//                                     and what was begun in one is gone
//   ivx.call(operation, arguments)    a promise of the answer; it fails when nobody knows whether it was done
//   ivx.look({line, standIn})         the line under the title, and whether it is not the car's own
//   "heard" {detail: {name, data}}    what the plugin tells beside its state (a card that Nina serves: nina.js)
//   ivx.kind                          card or full
"use strict"
globalThis.ivx = new class extends EventTarget {
    state = {}
    available = false
    link = "connecting"
    typing = false
    kind = new URLSearchParams(location.search).get("kind")
    #field = null   // for text, with the focus: {at, was}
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
        if (!this.typing) this.#leave()
        this.dispatchEvent(new Event("state"))
    }
    heard({name, data}) {   // IVI Core's: what the plugin tells beside its state
        this.dispatchEvent(new CustomEvent("heard", {detail: {name, data}}))
    }
    #leave() {
        const field = this.#field
        this.#field = null
        if (!field) return
        if ("value" in field.at) field.at.value = field.was     // so there is no "change" of it
        field.at.blur()
    }
    constructor() {
        super()
        const others = ["button", "checkbox", "color", "file", "image", "radio", "range", "reset", "submit"]
        addEventListener("focusin", event => {
            const at = event.composedPath()[0]      // also in a component's own tree
            const text = at.isContentEditable || at.localName === "textarea" || at.localName === "input" && !others.includes(at.type)
            this.#field = text ? {at, was: at.value} : null
            if (!this.typing) this.#leave()
        }, true)
        addEventListener("DOMContentLoaded", () => {
            new ResizeObserver(() => this.look({height: Math.ceil(document.body.getBoundingClientRect().height)})).observe(document.body)
        })
        addEventListener("load", () => this.#post("ready", {}))
    }
}
