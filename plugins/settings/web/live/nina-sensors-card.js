// nina-sensors-card: her Sensors card on her Home page, her own (the maintainer, 2026-12-08: "card should be from Nina
// because there is sensors and ventilation and everything in devices"), no longer the tuya plugin's: her home's rooms
// whichever plugin provides their devices (tuya, Home Assistant, a ventilation unit's own), and the machine she runs on
// when its temperature is supervised. The look is the tuya card's it replaces: folded, one line (a warning first, then
// the rooms' temperatures, humidity and ventilation); opened large (its icon), a block a room.
//
//   her rooms: her panel's view line rooms.nina (nina-live app/view.go watchRooms: her rooms' answer, a room with a
//     thermometer, a ventilation unit or a reading; its items {name, temperature, humidity, ventilation {power, preset},
//     thermometer, unit}), sticky on her panel (/api/state facts.view) and sent again as her world's readings change
//   this machine: the host plugin's state ({"ev": "plugin", "plugin": "host", "event": "host_state", supervise, celsius,
//     limit (where she warns), stop, over, stopping}), asked for once (plugin_call /ui/state). Not her world's own
//     reading of it (Self's machine_c): that stays after supervision is turned off or the plugin removed, and has no
//     stop. No host plugin, or its supervision off: no row.
//
// With neither a room nor the machine it is not shown (a deployment with no home and no supervised machine).
//
// A room's block, opened large, is a thing to touch (nina-live docs/design/card-gestures.md step 4): a "nina-gesture"
// event (bubbles, composed) {card: "sensors", kind: "touch", item: {skill: "home", class: "place", id: <the room's
// name in her home's model, the word her home's lines use>}}; her page sends it on (/api/do gesture), her rules decide
// whether she tells of it. A room with no reading now is not touchable (her host reads nothing of it: core.ReadPlace).
// The machine is not a place: its block is not either.
import "./nina-cards.js";
const { Base, port: P, stream } = window.Nina; // P: her panel's protocol (nina-port.js)
const esc = (s) => String(s ?? "").replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
const ROOMS = "rooms.nina";

// vent: a room's ventilation in a few words ("" when her world believes nothing of it now)
export function vent(r) {
  const v = r?.ventilation;
  if (!v) return r?.unit ? "🌀 ?" : "";
  return v.power === "on" ? `🌀 on${v.preset && v.preset !== "normal" ? ", " + v.preset : ""}` : "🌀 off";
}

// machine: the host plugin's state as her card shows it, null when there is no row (no plugin, not supervised, no
// reading yet): its temperature, where she warns and where it stops, and its level (0 fine, 1 at or over the warning,
// 2 at or over the stop)
export function machine(st) {
  if (!st || !st.supervise || typeof st.celsius !== "number") return null;
  const level = st.stopping || (st.stop != null && st.celsius >= st.stop) ? 2 : st.over || (st.limit != null && st.celsius >= st.limit) ? 1 : 0;
  return { celsius: st.celsius, limit: st.limit, stop: st.stop, zone: st.zone || "", level };
}

// place: a room's item, as a touch names it; null when there is nothing of it to read (no reading now)
export function place(r) {
  if (!r?.name || (r.temperature == null && r.humidity == null && !r.ventilation)) return null;
  return { skill: "home", class: "place", id: r.name };
}

// folded: the card's one line (HTML): the machine first when it warns, the rooms, then the machine when it is fine
export function foldedLine(rooms, m) {
  const parts = [];
  const mc = (m) => `this machine <b>${m.celsius.toFixed(1)}°</b>`;
  if (m && m.level === 2) parts.push(`<b class="stop">${mc(m)}: stopping at ${esc(m.stop)}°</b>`);
  else if (m && m.level === 1) parts.push(`<b class="warn">${mc(m)}: past ${esc(m.limit)}°</b>`);
  for (const r of rooms || []) {
    const t = r.temperature != null ? ` <b>${r.temperature.toFixed(1)}°</b>` : r.thermometer ? " –" : "";
    const h = r.humidity != null ? ` ${Math.round(r.humidity)} %` : "";
    const v = vent(r);
    parts.push(`${esc(r.name)}${t}${h}${v ? " " + esc(v) : ""}`);
  }
  if (m && m.level === 0) parts.push(mc(m));
  return parts.join(" · ");
}

class NinaSensorsCard extends Base {
  get css() {
    return `
      .rooms { display: flex; flex-direction: column; gap: 8px; margin: 6px 0; }
      .room { background: rgba(0,0,0,.35); border-radius: 12px; padding: 8px 12px; }
      .room .hd { display: flex; align-items: baseline; gap: 10px; } .room .hd b { font-weight: 600; text-transform: capitalize; flex: 1; }
      .room .hd .t { font-size: 1.5em; font-weight: 300; } .room .hd .h { opacity: .8; }
      .room .v { opacity: .85; font-size: .9em; margin-top: 2px; }
      .room.touch { cursor: pointer; } .room.touched { box-shadow: inset 0 0 0 2px #d97757; }
      .room.warn { background: rgba(190,120,20,.55); } .room.stop { background: rgba(180,30,20,.8); box-shadow: inset 0 0 0 2px #ff8a7a; }
      .room.stop .hd .t { font-weight: 600; }
      .sub b.warn, .sub b.warn b { color: #f5c26b; } .sub b.stop, .sub b.stop b { color: #ff8a7a; }
      ha-card.stop .title { color: #ff8a7a; }`;
  }
  setConfig(c) {
    this.c = c || {};
    if (this.root) return;
    const el = this.frame("weather", 2, "mdi:thermometer", this.c.title || "Sensors",
      this.c.expanded ? "your home's rooms, and the machine she runs on" : "temperature and humidity");
    el.innerHTML = `<div class="rooms"></div>`;
    el.querySelector(".rooms").addEventListener("click", (e) => { const b = e.target.closest?.(".room.touch"); if (b) this.touch(b); });
    el.querySelector(".rooms").addEventListener("keydown", (e) => { const b = e.target.closest?.(".room.touch"); if (b && (e.key === "Enter" || e.key === " ")) { e.preventDefault(); this.touch(b); } });
    this.rooms = null; // her rooms' items (null: her panel has not said yet)
    this.host = null; // the host plugin's last state
  }
  // folded on her Home page: one row (its head, the line on its second line); opened large: a block a room
  getCardSize() { return this.c?.expanded ? 4 : 1; }
  connectedCallback() {
    if (this.listening) return;
    this.listening = true;
    stream().addEventListener("ev", (m) => {
      const e = JSON.parse(m.data);
      if (e.ev === "view") this.view(e.lines);
      else if (e.ev === "plugin" && e.plugin === "host" && e.event === "host_state") { this.host = e; this.draw(); }
    });
    P.state().then((s) => { if (this.rooms === null && s.facts?.view) this.view(s.facts.view.lines); }).catch(() => {});
    // the machine's state, once (no host plugin: an error, and no row)
    P.act("plugin_call", JSON.stringify({ plugin: "host", path: "/ui/state", body: {} })).catch(() => {});
    this.draw();
  }
  // touch: a pointing at a room, sent as its item (the reference only); marked until another is touched
  touch(b) {
    this.touched = b.dataset.place;
    this.root.querySelectorAll(".room.touch").forEach((x) => x.classList.toggle("touched", x === b));
    this.dispatchEvent(new CustomEvent("nina-gesture", { bubbles: true, composed: true,
      detail: { card: "sensors", kind: "touch", item: { skill: "home", class: "place", id: b.dataset.place } } }));
  }
  view(lines) {
    const l = (lines || []).find((x) => x.key === ROOMS);
    this.rooms = Array.isArray(l?.items) ? l.items : [];
    this.draw();
  }
  draw() {
    if (!this.root) return;
    const q = (x) => this.root.querySelector(x), rooms = this.rooms || [], m = machine(this.host), big = !!this.c.expanded;
    this.style.display = big || rooms.length || m ? "" : "none"; // nothing of hers to show: not on her Home page
    q("ha-card").classList.toggle("stop", !!m && m.level === 2);
    if (!big) { // folded: only the head, its line the rooms' (a warning first)
      q(".content").style.display = "none";
      q(".sub").innerHTML = foldedLine(rooms, m) || (this.rooms === null ? "temperature and humidity" : "no sensor yet");
      return;
    }
    const box = q(".rooms"); box.replaceChildren();
    const block = (cls, name, t, h, v) => {
      const d = document.createElement("div"); d.className = "room" + (cls ? " " + cls : "");
      d.innerHTML = `<div class="hd"><b>${esc(name)}</b>${t}${h}</div>${v ? `<div class="v">${v}</div>` : ""}`;
      return d;
    };
    const mBlock = m && block(["", "warn", "stop"][m.level], "This machine", `<span class="t">${m.celsius.toFixed(1)}°</span>`, "",
      esc([m.level === 2 ? "past its stop: the machine stops her" : m.level === 1 ? "past where she warns" : "",
        m.limit != null ? `warns at ${m.limit} °C` : "", m.stop != null ? `stops at ${m.stop} °C` : "", m.zone].filter(Boolean).join(" · ")));
    if (mBlock && m.level > 0) box.append(mBlock); // a warning first
    for (const r of rooms) {
      const it = place(r);
      const t = r.temperature != null ? `<span class="t">${r.temperature.toFixed(1)}°</span>` : r.thermometer ? `<span class="t">–</span>` : "";
      const h = r.humidity != null ? `<span class="h">${Math.round(r.humidity)} %</span>` : "";
      const v = vent(r);
      const b = block("", r.name, t, h, v ? esc(v.replace("🌀 ", "🌀 ventilation ")) : "");
      if (it) { b.classList.add("touch"); b.dataset.place = it.id; b.setAttribute("role", "button"); b.tabIndex = 0; if (it.id === this.touched) b.classList.add("touched"); }
      box.append(b);
    }
    if (mBlock && m.level === 0) box.append(mBlock);
    if (!box.children.length) box.innerHTML = `<div class="note">no sensor yet: a plugin that brings your home's thermometers or ventilation (her Settings: Plugins), a room for each</div>`;
  }
}
customElements.define("nina-sensors-card", NinaSensorsCard);
