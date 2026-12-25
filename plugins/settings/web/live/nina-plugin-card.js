// nina-plugin-card: a plugin's card from its data (nina-live docs/design/qt-view.md, step 5): no card code of the
// plugin's. The plugin answers its card (plugin_call /ui/card; then a plugin event "ui_card" each time it changes);
// nina-tree.js draws it with her catalog's elements in her card's frame. A tap on an action calls the plugin
// (plugin_call, its path) with the card's values (each [data-name]: a field's, a toggle's "true"/"false", a choice's)
// and the action's own args over them; the plugin answers with its card again. A value the person is changing is
// kept through the card's redraws until an action is answered (a reading every 30 s redrew the form under the
// fingers). A Code element shows the image and text of the plugin's event it names (a pairing: never in the card).
//   cards.json: "settings": [["nina-plugin-card", {"plugin": "host"}]]
import { Base } from "./nina-ui.js";
import { port, panelOf } from "./nina-port.js"; // how her screens reach her panel: the only transport
import { treeHTML } from "./nina-tree.js";

class NinaPluginCard extends Base {
  setConfig(c) {
    this.c = c || {};
    if (this.root) return;
    this.P = port(panelOf(this.c));
    this.dirty = {}; this.codes = {};
    this.css = ".tree .row input[type=number] { flex: 0 0 110px; width: 110px; }"; // a number: its own width, its words beside it
    const el = this.frame("explain", 2, "mdi:tune-variant", this.c.title || this.c.plugin || "Plugin", "");
    el.innerHTML = `<div class="tree"><div class="empty">…</div></div><div class="note msg"></div>`;
    el.addEventListener("input", (ev) => { const n = ev.target.dataset?.name; if (n) this.dirty[n] = true; });
    el.addEventListener("change", (ev) => { const n = ev.target.dataset?.name; if (n) this.dirty[n] = true; });
    el.addEventListener("click", (ev) => { const b = ev.target.closest?.("[data-act]"); if (b) this.act(JSON.parse(b.dataset.act)); });
    if (this.isConnected) this.connectedCallback(); // put on her page before its config
  }
  connectedCallback() {
    if (this.listening || !this.P) return;
    this.listening = true;
    this.P.stream().addEventListener("ev", (m) => {
      const e = JSON.parse(m.data);
      if (e.ev !== "plugin" || e.plugin !== this.c.plugin) return;
      if (e.event === "ui_card") { const { ev, plugin, event, t, ...card } = e; this.take(card); }
      else if (this.codes[e.event] !== undefined || this.root.querySelector(`.code[data-event="${CSS.escape(e.event)}"]`)) this.code(e.event, e.data || e);
    });
    this.call("/ui/card").then((r) => { if (r?.error) this.root.querySelector(".sub").textContent = `the ${this.c.plugin} plugin is not running: ${r.error}`; });
  }
  call(path, body) {
    return this.P.act("plugin_call", JSON.stringify({ plugin: this.c.plugin, path, body: body || {} })).catch((e) => ({ error: String(e) }));
  }
  // values: the card's named values, as strings
  values() {
    const v = {};
    for (const i of this.root.querySelectorAll(".tree [data-name]")) {
      const n = i.dataset.name;
      if (i.type === "checkbox" && i.closest("label.choice")) { if (i.checked) v[n] = v[n] ? v[n] + "," + i.value : i.value; else v[n] ??= ""; }
      else if (i.type === "checkbox") v[n] = i.checked ? "true" : "false";
      else if (i.type === "radio") { if (i.checked) v[n] = i.value; else v[n] ??= ""; }
      else v[n] = i.value;
    }
    return v;
  }
  async act(a) {
    const msg = this.root.querySelector(".msg");
    msg.classList.remove("err"); msg.textContent = "…";
    const r = await this.call(a.path, { ...this.values(), ...(a.args || {}) });
    if (r?.error) { msg.classList.add("err"); msg.textContent = r.error; return; }
    msg.textContent = ""; this.dirty = {};
    if (this.card) this.take(this.card); // the values the person set give way to the plugin's (its card comes after)
  }
  take(card) {
    this.card = card;
    const q = (x) => this.root.querySelector(x);
    q(".title").textContent = card.title || this.c.plugin;
    q(".sub").textContent = card.sub || "";
    if (card.icon) q(".head ha-icon").setAttribute("icon", card.icon);
    q("ha-card").classList.toggle("alert", !!card.alert);
    const kept = {}; // what the person is changing: kept through the redraw
    for (const i of this.root.querySelectorAll(".tree [data-name]")) if (this.dirty[i.dataset.name]) kept[i.dataset.name + "\n" + (i.value ?? "")] = i.type === "checkbox" || i.type === "radio" ? i.checked : i.value;
    q(".tree").innerHTML = treeHTML(card) || '<div class="empty">Nothing yet.</div>';
    for (const i of this.root.querySelectorAll(".tree [data-name]")) {
      if (!this.dirty[i.dataset.name]) continue;
      if (i.type === "checkbox" || i.type === "radio") { const k = i.dataset.name + "\n" + i.value; if (k in kept) i.checked = kept[k]; }
      else { const k = Object.keys(kept).find((x) => x.startsWith(i.dataset.name + "\n")); if (k) i.value = kept[k]; }
    }
    for (const [ev, d] of Object.entries(this.codes)) this.code(ev, d);
  }
  // code: a Code element's image and text, from the plugin's own event ({} or no text: none shown)
  code(event, d) {
    this.codes[event] = d || {};
    const box = this.root.querySelector(`.code[data-event="${CSS.escape(event)}"]`);
    if (!box) return;
    box.hidden = !d?.text && !d?.qr;
    const img = box.querySelector("img"); img.src = d?.qr || ""; img.hidden = !d?.qr;
    box.querySelector(".ctext").textContent = d?.text || "";
  }
}
customElements.define("nina-plugin-card", NinaPluginCard);
