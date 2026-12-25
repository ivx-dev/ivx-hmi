// nina-tree.js (nina-live docs/design/qt-view.md, step 5): a plugin's card as data, drawn with her catalog's elements
// (nina-ui.js CATALOG). The data is fsttm-live api/panel/v1/panel.proto's Card as JSON: {title, sub, icon, scene, alert,
// content: [element]}, each element one key of row, field, slider, toggle, choice, switch, button, note, warn, heading,
// text, list, pill, empty, image, code. A car's Qt view draws the same data with its own components; this is the
// web's. Pure (no page): treeHTML(card) is the markup of its content, an action's tap a [data-act] (its JSON), each
// value an element with [data-name]. nina-plugin-card.js puts it on her screens.

export const esc = (s) => String(s ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
const attr = (k, v) => (v === undefined || v === null || v === "" ? "" : ` ${k}="${esc(v)}"`);
const act = (a) => (a?.path ? ` data-act="${esc(JSON.stringify({ path: a.path, args: a.args || {} }))}"` : "");
// hhmm: a time (Unix s) in this screen's own time of day
export const hhmm = (s) => new Date(s * 1000).toLocaleTimeString([], { hour: "2-digit", minute: "2-digit", hourCycle: "h23" });

const ELEMENTS = {
  row: (e) => `<div class="row">${e.label ? `<label>${esc(e.label)}</label>` : ""}${(e.items || []).map(element).join("")}</div>`,
  field: (e) => e.type === "select" || (e.options || []).length
    ? `<select data-name="${esc(e.name)}">${(e.options || []).map((o) =>
        `<option value="${esc(o.value)}"${o.value === (e.value ?? "") ? " selected" : ""}>${esc(o.text ?? o.value)}</option>`).join("")}</select>`
    : `<input data-name="${esc(e.name)}" type="${({ number: "number", url: "url", secret: "password" })[e.type] || "text"}"` +
      `${attr("value", e.value)}${attr("placeholder", e.placeholder)}${attr("min", e.min)}${attr("max", e.max)}${attr("step", e.step)}` +
      `${attr("maxlength", e.max_length)} autocomplete="off" spellcheck="false">`,
  slider: (e) => `<input type="range" data-name="${esc(e.name)}"${attr("min", e.min ?? 0)}${attr("max", e.max ?? 1)}${attr("step", e.step || "any")}${attr("value", e.value ?? 0)}><span class="val">${esc(e.value ?? 0)}</span>`,
  toggle: (e) => `<input type="checkbox" data-name="${esc(e.name)}"${e.on ? " checked" : ""}>`,
  choice: (e) => (e.options || []).map((o) => `<label class="choice"><input type="${e.multi ? "checkbox" : "radio"}" name="${esc(e.name)}"` +
    ` data-name="${esc(e.name)}" value="${esc(o.value)}"${o.on ? " checked" : ""}> ${esc(o.text ?? o.value)}</label>`).join(""),
  switch: (e) => `<button class="switch${e.on ? " on" : ""}"${act(e.act)} aria-label="${esc(e.label || "on or off")}"></button>`,
  button: (e) => `<button${e.ghost ? ' class="ghost"' : ""}${act(e.act)}>${esc(e.text)}</button>`,
  note: (e) => `<div class="note${e.error ? " err" : ""}">${esc(e.text)}</div>`,
  warn: (e) => `<div class="note"><span class="warn">${esc(e.text)}</span></div>`,
  heading: (e) => `<h4>${esc(e.text)}</h4>`,
  text: (e) => `<span class="u">${esc(e.text)}</span>`,
  // its time column only when one of its items has a time
  list: (e) => `<div class="list">${(e.items || []).map((i, _, all) => `<div class="item${i.mark ? " " + esc(i.mark) : ""}">` +
    `${all.some((x) => x.at) ? `<div class="when">${i.at ? esc(hhmm(i.at)) : ""}</div>` : ""}<div class="what"><b>${esc(i.what)}</b>${i.text ? `<div>${esc(i.text)}</div>` : ""}</div>` +
    `${i.button ? ELEMENTS.button(i.button) : ""}</div>`).join("")}</div>`,
  pill: (e) => `<span class="pill${e.state ? " " + esc(e.state) : ""}">${esc(e.text)}</span>`,
  empty: (e) => `<div class="empty">${esc(e.text || "Nothing yet.")}</div>`,
  image: (e) => `<img class="image"${attr("src", e.src)} alt="${esc(e.alt)}">`,
  code: (e) => `<div class="code" data-event="${esc(e.event)}" hidden><img alt="a code to scan"><div class="ctext"></div></div>`,
};

// element: one element's markup (an element not in her catalog: nothing, and told once in the console)
export function element(e) {
  const k = e && Object.keys(e).find((x) => ELEMENTS[x]);
  if (!k) { const n = e && Object.keys(e)[0]; if (n && !warned.has(n)) { warned.add(n); console.warn("not an element of her catalog:", n); } return ""; }
  return ELEMENTS[k](e[k] || {});
}
const warned = new Set();

export const treeHTML = (card) => (card?.content || []).map(element).join("");
export const KINDS = Object.keys(ELEMENTS);
