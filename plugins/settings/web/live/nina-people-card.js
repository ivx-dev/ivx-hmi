// nina-people-card: her People card (nina-live docs/design/card-gestures.md, step 2), opened from her top bar when
// some plugin provides contacts. Every book her host joins (app/contacts.go: Google's contacts, her WhatsApp book of
// the groups the person chose), never merged: two entries of one name stay two, each with its book's mark.
//
//   her host: panel actions contacts_find {words} (all with none) and contacts_read {id}, answered as her events
//     {"ev": "contacts", words, entries, unread, providers} and {"ev": "contact", entry}. An entry: {id, provider,
//     class (person, group), name, number (…1234), mail [jane.doe], groups, members, parts (mail, whatsapp),
//     favourite}: masked, the whole addresses stay with her host.
//   rows: people (name, ★ when one of their entries is a favourite; under it each of their entries: its book, mail
//     and WhatsApp marks, the number, their groups), then groups. A search field (the books' own find). A touch on an
//     entry opens it (read again by its id). With no words Google's book gives only the person's favourites (starred
//     in Google Contacts), each marked ★ (the user, 2026-12-14: "we display only favorites, and mark them like
//     favorite contacts"). A mail address is shown only to its @ (jane.doe), never its domain, and an entry with no
//     name is named by that (the user, 2026-12-14: the tablet's card showed "only domains, no names"; "only mail part
//     before at sign"), whatever her host sent.
//   a touch on an address: a pointing at it, the item's reference only (never a name or an address as text):
//     a "nina-gesture" event (bubbles, composed) {card: "people", kind: "touch", item: {skill: "contacts", class, id,
//     part}}; her page sends it on (claudia's gesture port, step 1).
import "./nina-cards.js";
const { Base, port: P, stream } = window.Nina; // P: her panel's protocol (nina-port.js)
const esc = (s) => String(s ?? "").replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
const BOOK = { "google-services": "Google", communication: "WhatsApp" }; // a book's mark (else its plugin's name)
const book = (p) => BOOK[p] || p;
// local: a mail address as the card shows it, only what comes before its @ (her host masks it so already)
export const local = (m) => String(m ?? "").split("@")[0];
// named: an entry's name, or with none what comes before its @
export const named = (e) => String(e.name || "").trim() || local((e.mail || [])[0]);
const FAV = `<span class="fav" title="Favourite" aria-label="favourite">★</span>`;

// people: the entries as rows, people under their name (one block a name, its entries in their order), then groups
export function rows(entries) {
  const people = [], groups = [], byName = new Map();
  for (const e of entries || []) {
    if (e.class === "group") { groups.push(e); continue; }
    const name = named(e), k = name.toLowerCase();
    let r = byName.get(k);
    if (!r) { r = { name, entries: [], favourite: false }; byName.set(k, r); people.push(r); }
    r.entries.push(e);
    r.favourite = r.favourite || !!e.favourite;
  }
  return { people, groups };
}

// item: an address's reference, as a gesture names it
export const item = (e, part) => ({ skill: "contacts", class: e.class, id: e.id, part });

class NinaPeopleCard extends Base {
  get css() {
    return `
      .people { display: flex; flex-direction: column; gap: 6px; }
      .who { background: rgba(0,0,0,.35); border-radius: 12px; padding: 6px 10px; }
      .who > b { display: block; font-weight: 600; margin-bottom: 2px; }
      .fav { color: #d97757; margin-left: 6px; font-weight: 400; }
      .entry { display: flex; flex-wrap: wrap; align-items: baseline; gap: 4px 8px; cursor: pointer; padding: 3px 0; font-size: .92em; }
      .entry .g { opacity: .7; font-size: .9em; }
      .hd { font-size: .78em; letter-spacing: .06em; text-transform: uppercase; opacity: .6; margin: 10px 0 2px; }
      .addr { display: flex; flex-direction: column; gap: 6px; margin: 6px 0; }
      .addr button { text-align: left; }
      .addr button.on { background: #d97757; }`;
  }
  setConfig(c) {
    this.c = c || {};
    if (this.root) return;
    const el = this.frame("agenda", 2, "mdi:account-multiple", "", "");
    // the one head of her panels (nina-live docs/design/google-panels.md): its search, ↗ Google's contacts, ×
    window.Nina.ui.panelHead(this, { label: "People", title: this.c.title || "People", search: "Find a name", open: "https://contacts.google.com/" }).classList.add("find");
    el.innerHTML = `<div class="note unread" hidden></div><div class="list"><div class="empty">…</div></div>
      <div class="one" hidden><button class="ghost back">← People</button><div class="who one-who"></div><div class="addr"></div><div class="note said" hidden></div></div>`;
    const q = (s) => this.root.querySelector(s);
    this.words = "";
    let t = 0;
    q(".find").addEventListener("input", (e) => { const w = e.target.value.trim(); clearTimeout(t); t = setTimeout(() => this.find(w), 250); }); // read now: once dispatched, the event's target is no longer the field
    q(".list").addEventListener("click", (e) => { const r = e.target.closest?.(".entry"); if (r) this.read(r.dataset.id); });
    q(".back").addEventListener("click", () => this.list());
    q(".addr").addEventListener("click", (e) => { const b = e.target.closest?.("button[data-part]"); if (b) this.touch(b); });
  }
  getCardSize() { return 6; }
  connectedCallback() {
    if (this.listening) return;
    this.listening = true;
    stream().addEventListener("ev", (m) => {
      const e = JSON.parse(m.data);
      if (e.ev === "contacts" && (e.words || "") === this.words) this.take(e);
      else if (e.ev === "contact" && e.entry?.id === this.opening) this.show(e.entry);
    });
    this.find("");
  }
  find(words) {
    this.words = words;
    P.act("contacts_find", JSON.stringify({ words })).catch(() => this.say("her contacts could not be asked"));
  }
  read(id) {
    this.opening = id;
    P.act("contacts_read", JSON.stringify({ id })).catch(() => this.say("that entry is no longer in its book"));
  }
  say(text) { this.list(); this.root.querySelector(".list").innerHTML = `<div class="empty">${esc(text)}</div>`; }
  list() { this.root.querySelector(".one").hidden = true; this.root.querySelector(".list").hidden = false; this.root.querySelector(".find").hidden = false; }
  // take: her host's answer to a find, drawn (people, then groups)
  take(e) {
    this.list();
    const box = this.root.querySelector(".list"), un = this.root.querySelector(".unread");
    const { people, groups } = rows(e.entries);
    un.hidden = !(e.unread || []).length;
    un.textContent = (e.unread || []).length ? `Not read now: ${e.unread.map(book).join(", ")}.` : "";
    if (!(e.providers || []).length) { box.innerHTML = `<div class="empty">No book yet: a plugin that provides contacts (her Settings: Plugins).</div>`; return; }
    if (!people.length && !groups.length) { box.innerHTML = `<div class="empty">${this.words ? `No one called “${esc(this.words)}”.` : "No one yet."}</div>`; return; }
    const line = (x) => `<div class="entry" data-id="${esc(x.id)}" role="button" tabindex="0"><span class="pill">${esc(book(x.provider))}</span>` +
      (x.mail || []).map((m) => `<span>✉ ${esc(local(m))}</span>`).join("") + (x.number ? `<span>☏ ${esc(x.number)}</span>` : "") +
      (x.groups?.length ? `<span class="g">${esc(x.groups.join(", "))}</span>` : "") + (x.members ? `<span class="g">${x.members} here</span>` : "") + `</div>`;
    box.innerHTML = people.map((r) => `<div class="who"><b>${esc(r.name)}${r.favourite ? FAV : ""}</b>${r.entries.map(line).join("")}</div>`).join("") +
      (groups.length ? `<div class="hd">Groups</div>` + groups.map((g) => `<div class="who"><b>${esc(g.name)}</b>${line(g)}</div>`).join("") : "");
  }
  // show: one entry, as its book read it again: each address a thing to point at
  show(x) {
    const q = (s) => this.root.querySelector(s);
    this.entry = x;
    q(".list").hidden = true; q(".find").hidden = true; q(".unread").hidden = true; q(".one").hidden = false; q(".said").hidden = true;
    q(".one-who").innerHTML = `<b>${esc(named(x))}${x.favourite ? FAV : ""}</b><span class="pill">${esc(book(x.provider))}</span>` +
      (x.groups?.length ? ` <span class="g">${esc(x.groups.join(", "))}</span>` : "");
    const addr = [];
    if ((x.parts || []).includes("mail")) for (const m of x.mail || []) addr.push(`<button class="ghost" data-part="mail">✉ ${esc(local(m))}</button>`);
    if ((x.parts || []).includes("whatsapp")) addr.push(`<button class="ghost" data-part="whatsapp">${x.class === "group" ? `WhatsApp group${x.members ? ` · ${x.members} here` : ""}` : `WhatsApp ☏ ${esc(x.number || "")}`}</button>`);
    q(".addr").innerHTML = addr.join("") || `<div class="empty">No address in this entry.</div>`;
  }
  // touch: a pointing at one of the entry's addresses, sent as its reference
  touch(b) {
    if (!this.entry) return;
    this.root.querySelectorAll(".addr button").forEach((x) => x.classList.toggle("on", x === b));
    this.dispatchEvent(new CustomEvent("nina-gesture", { bubbles: true, composed: true,
      detail: { card: "people", kind: "touch", item: item(this.entry, b.dataset.part) } }));
  }
}
customElements.define("nina-people-card", NinaPeopleCard);
