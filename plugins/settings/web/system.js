// The subjects of the group System: day and night, the Wi-Fi and the car's software. Day and night and the software are Nina's to answer: she keeps the choice in the one profile and
// tells the System UI (/api/appearance), and she asks Theia's UCM, which judges (/api/software, IVX-PLT-UPD v0.1 §6). What is lit is her word and
// not the press. A Nina that has one of them not ("not in the car") has no such subject.
import {ask} from "./data.js"
import {esc, sentence, sign, button, off, chip, warning, note} from "./parts.js"

const absent = answer => /^not in (a|the) car/.test(answer?.error ?? "")
let draw = () => {}
export const begin = drawn => { draw = drawn; readLook(); readWifi(); readSoftware() }

// ---- day and night
const Choices = {
    auto: ["Auto", "auto", "Light from sunrise to sunset where the car is, dark at night."],
    light: ["Light", "sun", "Stays light until you choose Auto again."],
    dark: ["Dark", "moon", "Stays dark until you choose Auto again."],
}
const look = {choice: "", wrong: "", busy: false, away: false}
async function readLook() {
    const answer = await ask("/api/appearance", {do: "state"}).catch(() => null)
    if (!answer) return     // Nina away a moment: what is on the screen stays
    look.away = absent(answer)
    if (Choices[answer.choice]) look.choice = answer.choice
    else look.wrong = answer.error || "Nina does not say which it is"
    draw()
}
const appearance = {id: "look", icon: "sun", name: "Appearance", there: () => !look.away || !!look.choice, view: () => ({sub: "Day and night",
    body: `<div class="modes">${Object.entries(Choices).map(([key, [words, icon]]) => chip(["look", key], key === look.choice, sign(icon) + words, off(look.busy))).join("")}</div>
        <p class="said">Now: <b>${ivx.mode === "day" ? "light" : "dark"}</b></p>${look.choice ? note(Choices[look.choice][2]) : ""}${look.wrong ? warning(esc(sentence(look.wrong))) : ""}`})}

// ---- Wi-Fi: only where the plugin is. IVI Core says which network is in use (its `in_settings`), and opens its own page (view.configure), which
// leads back here. Nina is asked for nothing.
const net = {there: false, says: ""}
async function readWifi() {
    const its = await ivx.call("settings_of", {name: "wifi"}).catch(() => null)
    net.there = !!its?.panel
    net.says = its?.state?.in_settings ?? ""
    draw()
}
ivx.addEventListener("others", readWifi)
const wifi = {id: "wifi", icon: "wifi", name: "Wi-Fi", there: () => net.there, view: () => ({sub: "The network the car is on",
    body: `<p class="said strong">${esc(net.says || "It is starting")}</p><div class="foot">${button(["wifi"], "Choose a network", "go")}</div>`})}

// ---- the car's software. While a step is under way and somebody looks, it is asked every 2 s. An install may restart the page: it reads anew.
const UnderWay = ["checking", "downloading", "installing"]
const Steps = {checking: 1, offered: 1, downloading: 2, installing: 3}
const when = seconds => seconds ? `Checked ${new Date(seconds * 1000).toLocaleString([], {day: "numeric", month: "short", hour: "2-digit", minute: "2-digit"})}` : ""
// Before it lays anything the car waits, and UCM's reason says for what (ivx-bundle's parked: "waiting for the call to end").
const waits = at => /^waiting for ./.test(at.reason || "") ? `Waits ${at.reason.slice("waiting ".length)}` : ""
const Said = {
    unknown: at => [`Software ${at.runs || "unknown"}`, when(at.checked_at)],
    up_to_date: at => [`Software ${at.runs || "unknown"}, up to date`, when(at.checked_at)],
    checking: () => ["Asking for an update…", ""],
    offered: at => [`${at.offered} is ready to install`, at.runs ? `The car runs ${at.runs}` : ""],
    downloading: at => [`Downloading ${at.offered}…`, "You can drive on."],
    installing: at => waits(at) ? [waits(at), `Then ${at.offered} goes in by itself.`] : [`Installing ${at.offered}`, "Do not switch the car off."],
    done: at => [`Updated to ${at.runs}`, ""],
    failed: at => ["The update did not go in", `${sentence(at.reason)} The car runs ${at.runs}.`],
    no_server: at => ["The update server cannot be reached", sentence(at.reason)],
}
const software = {at: null, wrong: "", busy: false, away: false}
let next = 0
export async function readSoftware() {
    clearTimeout(next)
    const at = await ask("/api/software", {do: "state"}).catch(() => null)
    if (at) {       // Nina away a moment (she or the page restarts): what is on the screen stays
        software.away = absent(at)
        software.at = at
    }
    if (UnderWay.includes(software.at?.step) && !document.hidden) next = setTimeout(readSoftware, 2000)
    draw()
}
document.addEventListener("visibilitychange", () => { if (!document.hidden) { readWifi(); readSoftware() } })
const soft = {id: "software", icon: "down", name: "Software", there: () => !!software.at && !software.away, view() {
    const at = software.at, sub = "The car’s own, and its updates", known = at.valid !== false && Said[at.step]
    if (at.valid === false) return {sub, body: `<p class="said strong">No update is started from here</p>${note(esc(sentence(at.reason)))}`}
    if (!known) return {sub, body: `<p class="said strong">${esc(sentence(at.error || "the update service does not answer"))}</p>`}
    const [title, words] = known(at), step = Steps[at.step] ?? 0, going = UnderWay.includes(at.step), park = at.step === "offered" && at.parked === false
    return {sub, body: `<p class="said strong">${esc(title)}</p>${note(esc(words))}` +
        (step ? `<div class="steps">${["Check", "Download", "Install"].map((name, n) => `<span class="${n + 1 < step || at.step === "offered" && !n ? "was" : n + 1 === step && going ? "is" : ""}">${name}</span>`).join("")}</div>` : "") +
        (software.wrong ? warning(esc(sentence(software.wrong))) : "") +
        `<div class="foot">${button(["software"], ["offered", "downloading", "installing"].includes(at.step) ? "Update" : "Check for update", "go", off(going || park || software.busy))}${park ? warning("Park the car to update") : ""}</div>`}
}}
export const subjects = [appearance, wifi, soft]
export const actions = {
    look: async (ui, choice) => {
        look.busy = true
        look.wrong = ""
        draw()
        const answer = await ask("/api/appearance", {do: "set", choice}).catch(() => null)
        look.busy = false
        if (answer?.done && Choices[answer.choice]) look.choice = answer.choice
        else look.wrong = answer ? answer.error || answer.reason || "it was not kept" : "Nina does not answer"
    },
    wifi: async () => (await ivx.call("settings_of", {name: "wifi", open: true}).catch(() => null))?.done ? "" : "it cannot be opened now",
    software: async () => {
        const at = software.at
        software.busy = true
        software.wrong = ""
        draw()
        const answer = await ask("/api/software", at.step === "offered" ? {do: "install", release: at.offered} : {do: "check"}).catch(() => null)
        software.busy = false
        software.wrong = !answer ? "Nina does not answer" : answer.error || (answer.accepted ? "" : answer.reason || "it was not taken")
        await readSoftware()
    },
}
