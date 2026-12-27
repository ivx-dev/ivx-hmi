// What a plugin's page has of its plugin: <script src="/-/ivx.js"></script>, before its own scripts.
//
//   ivx.state, .available, .link      as a QML panel's `model` (ivi-core/NodeModel.h); the event "state" at each change
//   ivx.typing                        text may be typed: the car is known to be parked. Else no field for text keeps the focus,
//                                     and what was begun in one is gone
//   ivx.folded                        it is in the left pane, and that is folded away: not seen (document.hidden), and not left
//   ivx.room                          how much of the screen its expanded view has: third, two_thirds or whole. In a third a page shows
//                                     its simple view, else its full one; the event "state" when it changes
//   ivx.view                          which of its views (view.views in plugin.yaml) its full page shows: one's id, or "" for its own
//                                     page; the top bar's buttons and Nina choose it. The event "state" when it changes
//   ivx.look({act: "play"})           a compact card: one button of IVI Core's at the end of its line, with this sign, and the page
//                                     stands over the line and not under it. The event "act" when it is pressed. As the page
//                                     grows, the card is brought into view. "": no button; off: true: it cannot be pressed now;
//                                     on: true: something goes on in it
//   ivx.seen                          of a page with such a button: all of it is on the screen. While something goes on in it, it is
//                                     brought into view when a person comes back to it, and not when they scroll it
//                                     away; pressed with the sign "play", in any case
//   ivx.look({begun: ms})             when what plays in it was begun anew, for the log: a film that is moved goes on, and says nothing
//   ivx.call(operation, arguments)    a promise of the answer; it fails when nobody knows whether it was done
//   ivx.look({line, standIn})         the line under the title, and whether it is not the car's own
//   "heard" {detail: {name, data}}    what the plugin tells beside its state (a card that Nina serves: nina.js)
//   "dial" {detail: {dial, by}}       the car's dials, on the settings page while the dial stands in this page, else while
//                                     look({dials: true}): dial "right" or "left", by -1 or 1, 0 is pressed; "in" and "out"
//                                     say that the dial came (by 1 from above, -1 from below) and went
//   ivx.look({dials, mark, rest})         both dials are for this page (else left is the volume, and right pressed leads out);
//                                     where the dial stands: [x, y, width, height], or null. The mark is drawn for it.
//                                     rest: how many places are before it and after it, [n, n]; past them the dial goes on
//                                     to what is beside the page
//   "point" {detail: {name}}          on the page of the settings: a person pressed Configure of this plugin elsewhere
//   "others"                          on that page too: something of a plugin of this car is another than it was
//   ivx.kind                          card, full or pane; of a plugin with `view: {moves: true}` it changes, with the event "state":
//                                     the same page is the card and then the opened panel, and is not loaded anew
//   ivx.named                         this car says who shows a page to the hosts of its plugin; else none of them is reached
"use strict"
// The car's typeface (IVX-HMI 8.1), of the image and not of a host. Live's cards are not changed, and ask for Roboto: it is that for them.
for (const name of ["Roboto Flex", "Roboto"]) {
    const face = new FontFace(name, "url(/-/font)", {weight: "100 1000"})
    document.fonts.add(face)
    face.load().catch(() => document.fonts.delete(face))      // not installed: the next of the page's list
}
globalThis.ivx = new class extends EventTarget {
    state = {}
    available = false
    link = "connecting"
    typing = false
    folded = false
    room = "two_thirds"
    view = ""
    seen = true
    kind = new URLSearchParams(location.search).get("kind")
    named = new URLSearchParams(location.search).has("named")
    #field = null   // for text, with the focus: {at, was}
    #look = {line: "", standIn: false, height: 0, act: "", on: false, off: false, dials: false, mark: null, rest: null, begun: 0}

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
    acted() {   // the button's
        this.dispatchEvent(new Event("act"))
    }
    pointed(what) {   // the System UI's
        this.dispatchEvent(new CustomEvent("point", {detail: what}))
    }
    others() {   // IVI Core's
        this.dispatchEvent(new Event("others"))
    }
    turned(what) {   // the System UI's
        this.dispatchEvent(new CustomEvent("dial", {detail: what}))
    }
    #leave() {
        const field = this.#field
        this.#field = null
        if (!field) return
        if ("value" in field.at) field.at.value = field.was     // so there is no "change" of it
        field.at.blur()
    }
    async #choose(select) {
        // A page as high as its content is seen in part: the list stands in that, under its field, over it, or where it fits.
        const seen = await this.#post("room", {}).catch(() => null)
        const {top, bottom} = seen?.bottom > seen?.top ? seen : {top: 0, bottom: innerHeight}
        document.querySelector("ivx-choice")?.remove()      // of another touch meanwhile
        const over = document.createElement("ivx-choice"), at = over.attachShadow({mode: "open"}), box = select.getBoundingClientRect()
        at.innerHTML = `<style>
            :host { position: fixed; inset: 0; z-index: 2147483647; }
            div { position: absolute; box-sizing: border-box; overflow-y: auto; border: 1px solid #6b625b; border-radius: 12px; background: #211c19; }
            button { display: block; width: 100%; min-height: 48px; padding: 8px 16px; border: 0; background: none; color: #f3eee8; font: inherit; text-align: left; }
            button[aria-selected=true] { background: #d9775755; } button:disabled { opacity: .5; }</style><div role="listbox"></div>`
        const rows = at.querySelector("div")
        Object.assign(rows.style, {left: box.left + "px", width: box.width + "px", maxHeight: Math.min(bottom - top - 8, 400) + "px"})
        for (const option of select.options) {
            const row = document.createElement("button")
            row.textContent = option.label
            row.disabled = option.disabled
            row.setAttribute("role", "option")
            row.setAttribute("aria-selected", option.selected)
            row.addEventListener("click", () => {
                if (option.selected || !select.contains(option)) return
                option.selected = true
                select.dispatchEvent(new Event("input", {bubbles: true, composed: true}))
                select.dispatchEvent(new Event("change", {bubbles: true}))
            })
            rows.append(row)
        }
        over.addEventListener("click", event => { if (event.composedPath()[0] !== rows) over.remove() })
        document.body.append(over)
        const high = rows.offsetHeight, under = box.bottom + 4, above = box.top - 4 - high
        rows.style.top = (under + high <= bottom - 4 ? under : above >= top + 4 ? above : bottom - 4 - high) + "px"
        at.querySelector("[aria-selected=true]")?.scrollIntoView({block: "nearest"})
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
        // The engine's own list of a <select> takes a touch and is not in the window's picture (seen on the host): so it opens here.
        const list = event => event.composedPath().find(at => at.localName === "select" && !at.multiple && !at.disabled)
        addEventListener("mousedown", event => list(event) && event.preventDefault(), true)
        addEventListener("click", event => list(event) && this.#choose(list(event)), true)
        addEventListener("DOMContentLoaded", () => {
            new ResizeObserver(() => this.look({height: Math.ceil(document.body.getBoundingClientRect().height)})).observe(document.body)
        })
        addEventListener("load", () => this.#post("ready", {}))
        // A page as high as its content scrolls nothing: a finger and a wheel scroll what it stands in, but for a place in
        // the page that takes them. An element that takes some touches only says `data-scrolls` at the pointerdown of another.
        const whole = () => this.kind === "full"
        const own = event => event.composedPath().some(at => {
            if (!(at instanceof Element) || at.hasAttribute("data-scrolls")) return false
            if (at.localName === "input" && at.type === "range") return true
            const style = getComputedStyle(at)
            return event.type !== "wheel" && !/auto|manipulation|pan-y/.test(style.touchAction) ||
                   /auto|scroll/.test(style.overflowY) && at.scrollHeight > at.clientHeight + 1 && at !== document.documentElement && at !== document.body
        })
        addEventListener("touchstart", event => whole() || this.#post("touch", {own: event.touches.length > 1 || own(event)}), {capture: true, passive: true})
        addEventListener("wheel", event => whole() || own(event) || event.ctrlKey || this.#post("wheel", {by: event.deltaY}), {capture: true, passive: true})
    }
}
