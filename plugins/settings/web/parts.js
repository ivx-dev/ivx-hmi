// What every subject of the settings is made of: text made safe, signs, buttons, switches, and a row that flows sideways.
export const esc = text => String(text ?? "").replace(/[&<>"']/g, at => `&#${at.charCodeAt(0)};`)
// A plugin has a name for the machine alone: "web-radio" is read as "Web radio", and a person's, "persona-nora" (protocol/README.md), as "Nora".
export const called = name => (text => text.charAt(0).toUpperCase() + text.slice(1))(String(name).replace(/^persona-/, "").replace(/[-_]+/g, " ").trim())
export const begun = text => text ? text.charAt(0).toUpperCase() + text.slice(1) : ""
export const sentence = why => why ? begun(why) + (/[.!?…]$/.test(why) ? "" : ".") : ""

const Signs = {
    person: "M12 4a4 4 0 1 0 0 8 4 4 0 0 0 0-8M4 21c1-5 4-6.5 8-6.5s7 1.5 8 6.5", wrench: "M20 7a5 5 0 0 1-7 5.5L6 20l-2.5-2.5L11 10a5 5 0 0 1 6-6.5L14 7l2.5 2.5z",
    wifi: "M2.5 9a14 14 0 0 1 19 0M5.5 12.5a9.5 9.5 0 0 1 13 0M8.8 16a5 5 0 0 1 6.4 0M12 19.5v.2", app: "M5 5h5v5H5zM14 5h5v5h-5zM5 14h5v5H5zM14 14h5v5h-5z", radio: "M3 9h18v11H3zM7 9l10-5M8 12.5a2 2 0 1 0 0 4 2 2 0 0 0 0-4M14 13h4M14 16.5h4",
    map: "M9 4 3 6.5V20l6-2.5 6 2.5 6-2.5V4l-6 2.5zM9 4v13.5M15 6.5V20", phone: "M5 4h3l2 5-2.5 1.5a11 11 0 0 0 6 6L15 14l5 2v3a2 2 0 0 1-2 2A16 16 0 0 1 3 6a2 2 0 0 1 2-2z",
    ear: "M7 9a5 5 0 0 1 10 0c0 4-3.5 4.5-3.5 8a3 3 0 0 1-5.5 1.5M10 9.5a2 2 0 0 1 4 0c0 1.5-2 1.5-2 3.5", bell: "M4 5h16v11H11l-5 4v-4H4zM8 9h8M8 12h5",
    mood: "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18M8 14.5c2 2.5 6 2.5 8 0M9 9.5v.5M15 9.5v.5", bubble: "M4 9v6h3l5 4V5L7 9zM15.5 9a4 4 0 0 1 0 6M18.5 6a8 8 0 0 1 0 12",
    google: "M4 6h16v14H4zM4 10h16M8 3v4M16 3v4M9 15l2 2 4-4", down: "M12 3v12M7 10.5 12 15.5l5-5M4 20h16", shop: "M4 9h16l-1 11H5zM8 9a4 4 0 0 1 8 0",
    sun: "M12 7.5a4.5 4.5 0 1 0 0 9 4.5 4.5 0 0 0 0-9M12 2v2M12 20v2M2 12h2M20 12h2M5 5l1.4 1.4M17.6 17.6 19 19M5 19l1.4-1.4M17.6 6.4 19 5",
    moon: "M19.5 14.5A8 8 0 0 1 9.5 4.5a8 8 0 1 0 10 10z", auto: "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18M12 3v18M12 7l6-2M12 12h9M12 17l6 2",
    news: "M4 4h16v16H4zM8 9h8M8 12.5h8M8 16h5", seat: "M7 3l2 11h8M9 14l-1 6M17 14l1 6", back: "M15 5l-7 7 7 7", next: "M9 5l7 7-7 7", up: "M5 15l7-7 7 7", under: "M5 9l7 7 7-7",
    plus: "M12 5v14M5 12h14", play: "M8 5l11 7-11 7z", warn: "M12 4 2.5 20h19zM12 10v4.5M12 17.5v.2", ok: "M5 12.5l4.5 4.5L19 7.5",
}
export const sign = name => `<svg class="i" viewBox="0 0 24 24" aria-hidden="true"><path d="${Signs[name] ?? Signs.app}"/></svg>`
// A picture lies over what stands for it, which is seen while there is none or it does not load (page.js).
export const picture = from => from ? `<img src="${esc(from)}" alt="">` : ""
// What a press does is its words: `does` is the name of an action and what it is given, apart (page.js).
export const does = (...what) => `data-does="${esc(JSON.stringify(what))}"`
export const button = (what, words, kind = "", more = "") => `<button class="btn ${kind}" ${does(...what)} ${more}>${words}</button>`
export const off = yes => yes ? "disabled" : ""
export const toggle = (what, on, title, words = "") => `<div class="field"><button class="sw" role="switch" aria-checked="${!!on}" ${does(...what)}><span><b>${title}</b>${words}</span><i></i></button></div>`
export const chip = (what, on, words, more = "") => `<button class="chip" ${does(...what)} aria-pressed="${!!on}" ${more}>${words}</button>`
export const pick = (what, title, value) => `<div class="field"><button class="pick" ${does(...what)}><span>${title}</span><b>${value}</b></button></div>`
export const back = (what, title, picture = "") => `${button(what, sign("back"), "sq", 'aria-label="Back"')}${picture}<h2>${title}</h2>`
export const warning = words => `<p class="warn" role="status">${sign("warn")}<span>${words}</span></p>`
export const note = words => `<p class="inf">${words}</p>`
export const steps = (title, value, less, more, words) => `<div class="field time"><span>${title}</span>${button(less, "−", "sq", `aria-label="${words[0]}"`)}<b>${value}</b>${button(more, "+", "sq", `aria-label="${words[1]}"`)}</div>`
// A list that flows sideways, by the finger as the engine scrolls it, and stops at a whole piece. `key`: whose place is kept over a new drawing.
export const row = (key, pieces, kind = "") => `<div class="flow"><div class="row ${kind}" data-row="${key}">${pieces}</div>` +
    `<button class="hint l" ${does("step", -1)} aria-label="Back along the row">${sign("back")}</button><button class="hint n" ${does("step", 1)} aria-label="Further along the row">${sign("next")}</button></div>`
