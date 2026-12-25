// Home Assistant's two elements her cards are built of, for her own screens (the user, 2026-11-28: her
// cards off the Home Assistant dashboards, on her panel and the tablet). Inside Home Assistant its own are
// defined and this does nothing. ha-card: a block; ha-icon: her own line icons for the mdi names the
// cards use (the guest layer's style: one stroke, currentColor), a dot for any other.
import "./nina-icons.js"; // ha-icon (her shell imports only that: nina-pages.js)

if (!customElements.get("ha-card")) customElements.define("ha-card", class extends HTMLElement {
  connectedCallback() { if (!this.style.display) this.style.display = "block"; }
});
