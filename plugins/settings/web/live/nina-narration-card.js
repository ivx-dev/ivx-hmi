// Nina's narration card, "what I am doing and why" (acasa ha-ui, 2026-12-01; narration Part B, subject
// s-968cccb5). One or two plain sentences per chain of her domain models (a request and what came of it; a
// reading and what she concluded), told as it happens by a local model; a refusal, a doubt, a held request and
// a surprise said as such. Each sentence opens (a tap) to the rules and the trace rows it came from: that link
// is the accountability. Fed by her panel's "narration" events (sticky: a page loading gets the last chains).
//
//   type: custom:nina-narration-card
//   max: 40                # entries kept and shown, newest first (default 40), in a list that scrolls
//   height: 320px          # the list's height (default 320px: it grows, the list scrolls)
//   commands: true         # her home's commands between the sentences (default true): what each tool call asked and
//                          # how it went, short, as "what Nina did at home" showed them apart (the user, 2026-12-02: the
//                          # same moments, the narration's trace and its commands, one list)
//
// Its switch is here, on Home (the user, 2026-12-05: her settings choose the models, this card turns it on and off); it
// shows when the narration's model is there. When Google is unavailable a chain is told on this machine. Beside her
// sentences, what she did: her home's commands and her other tools (calendar, lists, mail, weather, a delegated task).
//
// Her panel is NINA_PANEL on her own pages (fix/panel-origin: never another Nina's on 8770), else :8770.
import { Base } from "./nina-ui.js";
import { port, panelOf } from "./nina-port.js"; // how her screens reach her panel: the only transport
const ninaStream = (panel) => port(panel).stream(); // her panel's one stream a page (nina-port.js)

const PANEL = () => panelOf();
const setNarration = (o) => port(PANEL()).act("narration", o).catch((e) => ({ error: String(e) }));
// one copy of the narration's last event per page, for both cards
const narr = window.__ninaNarration || (window.__ninaNarration = {
  subs: new Set(), last: null, started: false,
  start() {
    if (this.started) return;
    this.started = true;
    port(PANEL()).state().then((s) => { if (s.facts?.narration && !this.last) this.put(s.facts.narration); }).catch(() => {});
    ninaStream(PANEL()).addEventListener("ev", (m) => { const e = JSON.parse(m.data); if (e.ev === "narration") this.put(e); });
  },
  put(e) { this.last = e; this.subs.forEach((f) => f(e)); },
  on(f) { this.subs.add(f); this.start(); if (this.last) f(this.last); },
});
const esc = (s) => String(s ?? "").replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
const hm = (at) => new Date(at * 1000).toLocaleTimeString([], { hour: "2-digit", minute: "2-digit", second: "2-digit", hourCycle: "h23" });
const KIND = { refusal: "refused", held: "held", surprise: "surprise", doubt: "doubt" };
// her home's tools, as the commands show them (the Home Assistant plugin's home log's names)
const TOOL = { home_lights: "lights", home_glow: "light colour", home_air: "ventilation", home_comfort: "comfort", home_media: "TV",
  home_music: "music", home_scenes: "the home's scene", home_timers: "timer", home_habits: "habits",
  // her other tools: what she is doing beyond the home (the user, 2026-12-05: a running narration of what happens)
  home_agenda: "agenda", calendar: "calendar", lists: "lists", mail: "mail", weather: "weather", delegate: "a task", explain: "explain" };
// a command: a home tool's call as one short line (what was asked, how it went), or null for another event
const command = (e) => {
  if (e.ev !== "tool" || !TOOL[e.name]) return null;
  const a = e.args || {}, r = e.result || {};
  const what = [(a.intent || a.action) && String(a.intent || a.action).toLowerCase(), a.device || a.room || a.genre || a.subject || a.query || a.goal || (a.days && `${a.days} days`)].filter(Boolean).join(" ");
  // a result with only an error (her voice's to a tool she was not given, before fsttm-live said its status) failed:
  // never shown as done (the user, 2026-12-14: "TV: play" where there is no TV, and nothing played)
  let text = String(r.text || r.error || ""), pending = false;
  text = text.replace(/\s*\(Sent to the device[^)]*\)\s*/i, () => { pending = true; return " "; }).trim();
  return { at: e.at || Date.now() / 1000, tool: TOOL[e.name], what, status: r.status || (r.error ? "error" : ""), text: text + (pending ? " · sent, the device has not confirmed yet" : "") };
};

class NinaNarrationCard extends Base {
  // her frame (nina-ui.js Base): the scene, the head (its switch in it), the list; its own: the entries
  get css() { return `
  ol { list-style: none; margin: 0; padding: 0 4px 0 0; overflow-y: auto; }
  li { margin: 0 0 8px; padding: 6px 8px; border-radius: 8px; background: rgba(0,0,0,.28); cursor: pointer; }
  li:hover { background: rgba(0,0,0,.4); }
  li .at { font-size: .75em; opacity: .6; margin-right: 6px; font-variant-numeric: tabular-nums; }
  li .pill { margin: 0 6px 0 0; font-weight: 600; }
  li .pill.remote { background: transparent; border: 1px solid #f0b08a; color: #f0b08a; }
  li .pill.surprise { background: #b0558f; } li .pill.held { background: #8a7a3c; } li .pill.batch { background: #44607a; }
  li .text { line-height: 1.35; }
  li.cmd { cursor: default; padding: 3px 8px; background: transparent; border-left: 2px solid rgba(240,160,60,.55); border-radius: 0 6px 6px 0;
           font-size: .88em; opacity: .9; }
  li.cmd.refused, li.cmd.error { border-left-color: #b0558f; }
  li.cmd b { font-weight: 600; }
  li .why { display: none; margin-top: 6px; font-size: .8em; line-height: 1.35; color: rgba(255,255,255,.82); }
  li.open .why { display: block; }
  .why h4 { margin: 6px 0 2px; font-size: .85em; font-weight: 600; opacity: .8; }
  .why .rule, .why .row { display: block; margin: 2px 0; padding-left: 8px; border-left: 2px solid rgba(217,119,87,.6); word-break: break-word; }
  .why .row { border-left-color: rgba(255,255,255,.25); font-family: ui-monospace, monospace; font-size: .92em; }
  .why .seq { opacity: .55; margin-right: 4px; }`; }
  setConfig(c) {
    this.c = Object.assign({ max: 40, height: "320px", commands: true }, c);
    if (this.root) return;
    const el = this.frame("explain", 2, "mdi:message-text-outline", "What I am doing and why", "");
    this.root.querySelector(".head").insertAdjacentHTML("beforeend", `<button class="switch" hidden title="narration on or off" aria-label="narration on or off"></button>`);
    el.innerHTML = `<div class="note off" hidden></div><ol></ol>
      <div class="empty">Nothing yet: when a rule of the home fires, I tell it here.</div><div class="note foot"></div>`;
    this.root.querySelector("ol").style.maxHeight = this.c.expanded ? "62vh" : `var(--list-height, ${this.c.height})`; // none on Home: its page scrolls
    this.items = [];
    this.cmds = []; // her home's commands (commands: true)
    this.opened = new Set();
  }

  connectedCallback() {
    if (this.started) return;
    this.started = true;
    this.root.querySelector(".switch").addEventListener("click", async () => {
      const r = await setNarration({ on: !this.state?.on });
      if (r.error) this.root.querySelector(".off").textContent = "not changed: " + r.error;
    });
    narr.on((e) => this.take(e)); // the last chains (sticky on her panel), then each one
    if (this.c.commands) { // her home's commands: those her panel kept (recent), then each one
      const put = (e) => { const c = command(e); if (!c) return false; this.cmds.push(c); if (this.cmds.length > 200) this.cmds.splice(0, this.cmds.length - 200); return true; };
      port(PANEL()).recent().then((d) => { for (const e of (Array.isArray(d) ? d : [])) put(e); this.draw(); }).catch(() => {});
      ninaStream(PANEL()).addEventListener("ev", (m) => { if (put(JSON.parse(m.data))) this.draw(); });
    }
  }

  take(e) {
    if (Array.isArray(e.history)) this.items = e.history.slice();
    else if (e.item) this.items.push(e.item);
    this.state = e.state;
    this.meta = { model: e.model, resident: e.resident_chars };
    this.draw();
  }

  draw() {
    const ol = this.root.querySelector("ol");
    const items = this.items.slice(-this.c.max).reverse(); // the newest first
    // her sentences and her home's commands, one list by time, the newest first, max in all
    const all = [...items.map((t) => ({ n: t, at: t.at || 0 })), ...(this.c.commands ? this.cmds.map((c) => ({ c, at: c.at })) : [])]
      .sort((a, b) => b.at - a.at).slice(0, this.c.max);
    this.root.querySelector(".empty").style.display = all.length || !(this.state?.available && this.state?.on) ? "none" : "";
    const last = this.items[this.items.length - 1];
    const st = this.state, sw = this.root.querySelector(".switch"), off = this.root.querySelector(".off");
    sw.hidden = !st?.available; // the switch only where the model is
    sw.classList.toggle("on", !!st?.on);
    const running = st?.available && st?.on;
    off.hidden = running;
    off.textContent = !st ? "" : !st.available ? `No narration on this device: ${st.why || "no model"}.`
      : st.provider === "google" ? "Narration is off. Turned on, what her rules did goes to Google (Gemma, with your Gemini key), with what was asked."
      : "Narration is off.";
    this.root.querySelector(".sub").textContent = running && last ? `${last.lag_s.toFixed(1)} s behind` : "";
    this.root.querySelector(".foot").textContent = !running ? ""
      : st.using === "google" ? `now: ${st.model} at Google, with your Gemini key: what the rules did and what was asked go to Google`
      : st.leaves_device ? `now: ${st.model} through OpenRouter (this device has no local model): chains leave the device, without the person's own words`
      : `now: ${st.model} on this device`;
    ol.innerHTML = all.map((en) => {
      if (en.c) { // a command: short, one line
        const c = en.c, how = c.status === "refused" ? " (refused)" : c.status === "error" ? " (failed)" : "";
        return `<li class="cmd ${esc(c.status)}"><span class="at">${hm(c.at)}</span><b>${esc(c.tool)}${c.what ? ": " + esc(c.what) : ""}</b>${how}${c.text ? " · " + esc(c.text) : ""}</li>`;
      }
      const t = en.n;
      const key = `${t.seq_from}-${t.seq_to}`;
      const tags = (KIND[t.kind] ? `<span class="pill ${esc(t.kind)}">${KIND[t.kind]}</span>` : "")
        + (t.batched ? `<span class="pill batch" title="the model was behind: ${t.chains} chains told together">${t.chains} together</span>` : "")
        + (t.where === "google" ? `<span class="pill remote" title="${t.model ? "told by " + esc(t.model) + " at Google" : "sent to Google, and not answered"}: what the rules did and what was asked left the device">Google</span>` : "")
        + (t.where === "openrouter" ? `<span class="pill remote" title="told by ${esc(t.model)} through OpenRouter: this chain left the device, without the person's own words">OpenRouter</span>` : "");
      const rules = (t.rules || []).map((r) => `<div class="rule"><b>${esc(r.domain)}</b> · ${esc(r.entry || r.name)}</div>`).join("");
      const rows = (t.rows || []).map((r) => `<div class="row"><span class="seq">#${r.seq} ${hm(r.at)}</span>${esc(r.text)}</div>`).join("");
      return `<li data-k="${key}" class="${this.opened.has(key) ? "open" : ""}">
        <span class="at">${hm(t.at)}</span>${tags}<span class="text">${esc(t.shown || t.text)}</span>
        <div class="why">${rules ? `<h4>The rules that fired</h4>${rules}` : ""}<h4>The trace rows (#${t.seq_from}–${t.seq_to})</h4>${rows}
          ${t.shown ? `<h4>As told (her English, which her voice and her record read)</h4><div class="rule">${esc(t.text)}</div>` : ""}<h4>Told by</h4><div class="rule">${esc(t.model || "nobody: the rows themselves")}${t.where === "google" ? (t.model ? " at Google (left the device)" : " (sent to Google, and not answered)") : t.where === "openrouter" ? " through OpenRouter (left the device)" : t.model ? " on this device" : ""}${t.error ? ` · ${esc(t.error)}` : ""}</div></div></li>`;
    }).join("");
    ol.querySelectorAll("li[data-k]").forEach((li) => li.addEventListener("click", () => {
      const k = li.dataset.k;
      this.opened.has(k) ? this.opened.delete(k) : this.opened.add(k);
      li.classList.toggle("open");
    }));
  }

  getCardSize() { return 4; }
}

// Her settings' narration card: the switch, where the narration runs (auto, this machine's model, OpenRouter, Google)
// and each one's model; what is there on this device. Saved in her log (the panel's action "narration").
//
//   type: custom:nina-narration-settings-card
class NinaNarrationSettingsCard extends Base {
  // a settings card as her others: her frame, catalog rows (a label, its controls), pills, notes; nothing of its own
  setConfig(c) {
    this.c = c || {};
    if (this.root) return;
    const el = this.frame("explain", 2, "mdi:message-text-outline", "Narration", "what her domains did and why, told on her screen as it happens");
    el.innerHTML = `
  <div class="row"><span class="state"></span></div>
  <div class="row"><label>Where</label>
    <label class="choice"><input type="radio" name="p" value="auto"> automatic</label>
    <label class="choice lp"><input type="radio" name="p" value="local"> this machine <span class="pill tl"></span></label>
    <label class="choice rp"><input type="radio" name="p" value="openrouter"> OpenRouter <span class="pill tr"></span></label>
    <label class="choice gp"><input type="radio" name="p" value="google"> Google (Gemma) <span class="pill tg"></span></label></div>
  <div class="row"><label>Local model</label><input type="text" class="lm" placeholder="gpt-oss:20b"></div>
  <div class="row"><label>OpenRouter</label><input type="text" class="rm" placeholder="openai/gpt-oss-20b"></div>
  <div class="row"><button class="save">Save</button><span class="note saved"></span></div>
  <div class="note gn" hidden>Google: Gemma, with your own Gemini key. <span class="warn">What her rules did then goes to Google</span>:
    the chain as this machine's model reads it: what was asked, the rooms, the rules and their lines. On Google's free tier,
    Google may use it to improve its products. If your key's project has billing, the calls may cost you money.
    When Google does not answer, the chain is told on this machine (its model, when it is there), else the rows themselves. Turn it on or off on Home.</div>
  <div class="note on1">This machine: its own model (Ollama, about 13 GB of GPU memory: the host); nothing leaves it. Where a device's
    config names OpenRouter, automatic uses its own model when it is there, else OpenRouter:
    <span class="warn">a chain then leaves the device</span> (the verbs, the domains and the rules' lines; never the person's own words),
    one paid call each, and its sentence is marked OpenRouter.</div>`;
    const q = (x) => this.root.querySelector(x);
    q(".save").addEventListener("click", async () => {
      const r = await setNarration({ provider: this.root.querySelector("input[name=p]:checked")?.value || "auto",
        local_model: q(".lm").value.trim(), remote_model: q(".rm").value.trim() });
      q(".saved").textContent = r.error ? "not saved: " + r.error : "saved";
      this.dirty = false;
      setTimeout(() => (q(".saved").textContent = ""), 3000);
    });
    this.root.querySelectorAll("input").forEach((i) => i.addEventListener("input", () => (this.dirty = true)));
  }
  connectedCallback() {
    if (this.listening) return;
    this.listening = true;
    narr.on((e) => this.take(e.state));
  }
  take(st) {
    if (!st) return;
    const q = (x) => this.root.querySelector(x);
    q(".tl").textContent = st.local_there ? "here" : "not here"; q(".tl").classList.toggle("ok", st.local_there);
    q(".tr").textContent = st.remote_there ? "key set" : "no key"; q(".tr").classList.toggle("ok", st.remote_there);
    q(".lp").style.opacity = st.local_there ? "" : ".5"; q(".rp").style.opacity = st.remote_there ? "" : ".5"; // not here: offered, dimmed
    // OpenRouter only where this device's config names it (the tablet, the phone): elsewhere not offered
    q(".tg").textContent = st.google_there ? "key set" : "no key"; q(".tg").classList.toggle("ok", !!st.google_there);
    q(".gp").hidden = !st.google_allowed; q(".gn").hidden = !st.google_allowed; q(".on1").hidden = !!st.google_allowed;
    for (const sel of [".rp", "input[value=auto]", ".rm"]) { const el = q(sel); (el.closest("label") || el.closest(".row") || el).hidden = !st.remote_allowed; }
    q(".state").innerHTML = !st.available ? `<span class="warn">${esc(st.why || "no model")}</span>`
      : `${st.on ? "telling" : "off (its switch is on Home)"}: ${esc(st.model)} ${st.using === "google" ? "at Google" : st.using === "openrouter" ? "through OpenRouter" : "on this machine"}`;
    if (this.dirty) return;
    const p = this.root.querySelector(`input[name=p][value="${st.provider || "auto"}"]`); if (p) p.checked = true;
    q(".lm").value = st.local_model || ""; q(".lm").placeholder = st.default_local || "gpt-oss:20b";
    q(".rm").value = st.remote_model || ""; q(".rm").placeholder = st.default_remote || "openai/gpt-oss-20b";
  }
  getCardSize() { return 4; }
}
if (!customElements.get("nina-narration-settings-card")) customElements.define("nina-narration-settings-card", NinaNarrationSettingsCard);

if (!customElements.get("nina-narration-card")) customElements.define("nina-narration-card", NinaNarrationCard);
window.customCards = window.customCards || [];
window.customCards.push({ type: "nina-narration-settings-card", name: "Nina's narration settings", description: "Where her narration runs and its models: this machine's, OpenRouter or Google's Gemma." });
window.customCards.push({ type: "nina-narration-card", name: "Nina's narration", description: "What I am doing and why: her domain models' chains told as they happen, each opening to its rules and trace rows." });
