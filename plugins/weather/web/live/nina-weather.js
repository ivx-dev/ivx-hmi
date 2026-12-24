// <nina-weather-card>: her Weather page (the user, 2026-11-29: "the forecast is underwhelming… add the graphics",
// after Weather Underground's 10-day graph). Today's summary on top, then a meteogram that scrolls left and right
// over the coming days: a strip of days (icon, high | low, rain), the temperature (with what it feels like and the
// dew point), the sky (clouds by height, humidity, pressure), and a compressed strip of rain and wind. A touch or a
// click puts a cursor on an hour and reads every value there.
//
// Data: her panel's weather_series action (nina-live services/weather: MET Norway's complete forecast, CC BY 4.0)
// answers with a weather_series event: hours for two or three days, then six-hour steps. The six-hour part is drawn
// as it is (its rain as six-hour bars, the lines through its points, a fainter band): no hours made up. A value
// Met.no does not give is a gap, never a zero.
//
//   ["nina-weather-card", {}]          config: panel (her panel's origin, default this page's), px_per_hour (4: a day 96 px)

import { mount } from "./nina-ui.js";
const SVGNS = "http://www.w3.org/2000/svg";
import { port, panelOf } from "./nina-port.js"; // how her screens reach her panel: the only transport
const stream = (panel) => port(panel).stream(); // her panel's one stream a page (nina-port.js)

const C = { temp: "#e0524a", feels: "#b862c8", dew: "#6aa84f", zero: "#4aa3df", cloud: "rgba(210,210,215,.38)", low: "rgba(210,210,215,.30)",
  hum: "#a9b24c", pres: "#ececec", rain: "#3d7be0", sum: "#7fb0ff", wind: "#5b8fd9", grid: "rgba(255,255,255,.07)", night: "rgba(0,0,0,.28)",
  axis: "rgba(255,255,255,.55)", now: "#fff", pop: "#3fa0e6", snow: "#e8f1ff" };

// the sun: rise and set (ms) for a day at a place (the usual low-precision solar formulas, a minute or two off)
function sunTimes(day, lat, lon) {
  const rad = Math.PI / 180, e = rad * 23.4397, J0 = 0.0009;
  const d = Date.UTC(day.getFullYear(), day.getMonth(), day.getDate(), 12) / 864e5 - 0.5 + 2440588 - 2451545;
  const lw = rad * -lon, phi = rad * lat, n = Math.round(d - J0 - lw / (2 * Math.PI)), ds = J0 + lw / (2 * Math.PI) + n;
  const M = rad * (357.5291 + 0.98560028 * ds);
  const L = M + rad * (1.9148 * Math.sin(M) + 0.02 * Math.sin(2 * M) + 0.0003 * Math.sin(3 * M)) + rad * 102.9372 + Math.PI;
  const dec = Math.asin(Math.sin(L) * Math.sin(e));
  const noon = 2451545 + ds + 0.0053 * Math.sin(M) - 0.0069 * Math.sin(2 * L);
  const cw = (Math.sin(-0.833 * rad) - Math.sin(phi) * Math.sin(dec)) / (Math.cos(phi) * Math.cos(dec));
  if (cw >= 1 || cw <= -1) return null; // polar night or day
  const set = 2451545 + J0 + (Math.acos(cw) + lw) / (2 * Math.PI) + n + 0.0053 * Math.sin(M) - 0.0069 * Math.sin(2 * L);
  const ms = (j) => (j + 0.5 - 2440588) * 864e5;
  return { rise: ms(noon - (set - noon)), set: ms(set) };
}

// a Met.no symbol as a small drawing (sun, moon, clouds, rain, snow, fog, thunder)
function icon(sym, size) {
  const s = String(sym || ""), base = s.split("_")[0], night = s.endsWith("_night");
  const sun = '<circle cx="9" cy="9" r="4.2" fill="#f7b32b"/><g stroke="#f7b32b" stroke-width="1.6" stroke-linecap="round">' +
    [0, 45, 90, 135, 180, 225, 270, 315].map((a) => { const r = a * Math.PI / 180; return `<line x1="${9 + 6.2 * Math.cos(r)}" y1="${9 + 6.2 * Math.sin(r)}" x2="${9 + 7.8 * Math.cos(r)}" y2="${9 + 7.8 * Math.sin(r)}"/>`; }).join("") + "</g>";
  const moon = '<path d="M12.5 3.5a6 6 0 1 0 4 9.6 5 5 0 0 1-4-9.6z" fill="#d9dde8"/>';
  const cloud = (dx, dy, k, fill) => `<path transform="translate(${dx} ${dy}) scale(${k})" d="M6 18h11a4 4 0 0 0 .6-8 5.5 5.5 0 0 0-10.6-1.2A4.6 4.6 0 0 0 6 18z" fill="${fill}"/>`;
  const drops = (n, col) => Array.from({ length: n }, (_, i) => `<line x1="${8 + i * 4}" y1="20" x2="${6.8 + i * 4}" y2="23" stroke="${col}" stroke-width="1.6" stroke-linecap="round"/>`).join("");
  const flakes = (n) => Array.from({ length: n }, (_, i) => `<circle cx="${8 + i * 4}" cy="21.5" r="1.2" fill="#e8f1ff"/>`).join("");
  let g;
  if (base === "clearsky") g = night ? moon : sun;
  else if (base === "fair" || base === "partlycloudy") g = (night ? moon : sun) + cloud(4, 3, 0.85, "#cfd3da");
  else if (base === "cloudy") g = cloud(0, 0, 1, "#c4c8cf");
  else if (base === "fog") g = '<g stroke="#c4c8cf" stroke-width="2" stroke-linecap="round"><line x1="4" y1="9" x2="20" y2="9"/><line x1="2" y1="13" x2="18" y2="13"/><line x1="5" y1="17" x2="21" y2="17"/></g>';
  else {
    const thunder = base.includes("thunder"), snow = base.includes("snow"), sleet = base.includes("sleet"), heavy = base.startsWith("heavy");
    g = (base.includes("showers") ? (night ? moon : sun) : "") + cloud(0, -2, 1, "#aeb3bc");
    g += snow ? flakes(heavy ? 3 : 2) : sleet ? drops(1, "#7fb0ff") + flakes(1) : drops(heavy ? 3 : 2, "#7fb0ff");
    if (thunder) g += '<path d="M13 15l-3 5h3l-2 4 5-6h-3l2-3z" fill="#f7d02b"/>';
  }
  return `<svg viewBox="0 0 24 24" width="${size}" height="${size}" aria-hidden="true">${g}</svg>`;
}

const COND = { clearsky: "Clear", fair: "Fair", partlycloudy: "Partly cloudy", cloudy: "Cloudy", fog: "Fog", lightrain: "Light rain", rain: "Rain",
  heavyrain: "Heavy rain", lightrainshowers: "Light showers", rainshowers: "Showers", heavyrainshowers: "Heavy showers", lightsnow: "Light snow",
  snow: "Snow", heavysnow: "Heavy snow", lightsnowshowers: "Snow showers", snowshowers: "Snow showers", lightsleet: "Light sleet", sleet: "Sleet",
  heavysleet: "Heavy sleet" };
const cond = (sym) => { const b = String(sym || "").split("_")[0]; return COND[b] || (b.includes("thunder") ? "Thunder" : b ? b[0].toUpperCase() + b.slice(1) : ""); };
const compass = (deg) => ["N", "NE", "E", "SE", "S", "SW", "W", "NW"][Math.round(((deg % 360) + 360) % 360 / 45) % 8];
const kmh = (ms) => ms * 3.6;
const f0 = (v) => (v == null ? "–" : Math.round(v).toString().replace("-", "−"));
const f1 = (v) => (v == null ? "–" : (Math.round(v * 10) / 10).toFixed(1));

class NinaWeatherCard extends HTMLElement {
  setConfig(c) {
    this.c = Object.assign({ px_per_hour: 4 }, c || {});
    if (this.root) return;
    this.root = mount(this, `
<style>
  :host { display: block; }
  .wx { position: relative; border-radius: 14px; overflow: hidden; color: #f3eee8; font: 13px/1.3 Roboto, "Noto Sans", system-ui, sans-serif;
        background: rgba(20,16,15,.28); text-shadow: 0 1px 2px rgba(0,0,0,.85); }
  /* one light veil over the whole card (today, the days, the axes, the graphs, the legend): the picture of the card it sits
     in seen through all of it, the text shadowed to be read (the user, 2026-12-02: no part of the frame solid) */
  .now { display: flex; align-items: center; gap: 12px; padding: 12px 14px 8px; }
  .now .big { font-size: 34px; font-weight: 300; letter-spacing: -1px; }
  .now .what { flex: 1; min-width: 0; }
  .now .what b { font-size: 15px; font-weight: 500; display: block; }
  .now .what span { opacity: .75; }
  .chart { position: relative; display: flex; }
  .ax { flex: none; width: 30px; }
  .ax.r { width: 36px; }
  .scroll { flex: 1; overflow-x: auto; overflow-y: hidden; -webkit-overflow-scrolling: touch; touch-action: pan-x; } /* her thin scrollbar: the sheet's */
  svg text { font: 10px Roboto, "Noto Sans", system-ui, sans-serif; fill: ${C.axis}; }
  .legend { display: flex; flex-wrap: wrap; gap: 2px 12px; padding: 2px 14px 2px; font-size: 11px; opacity: .8; }
  .legend span::before { content: ""; display: inline-block; width: 10px; height: 3px; margin-right: 5px; vertical-align: middle; background: var(--c); border-radius: 2px; }
  .src { padding: 2px 14px 10px; font-size: 10px; opacity: .5; }
  .msg { padding: 24px 14px; opacity: .8; }
</style>
<div class="wx">
  <div class="now"><div class="ic"></div><div class="big"></div><div class="what"><b></b><span></span></div></div>
  <div class="msg">Asking for the forecast…</div>
  <div class="chart" hidden><div class="ax l"></div><div class="scroll"></div><div class="ax r"></div></div>
  <div class="legend" hidden>
    <span style="--c:${C.temp}">Temperature °C</span><span style="--c:${C.feels}">Feels like</span><span style="--c:${C.dew}">Dew point</span>
    <span style="--c:#c8ccd2">Clouds %</span><span style="--c:${C.hum}">Humidity %</span><span style="--c:${C.pres}">Pressure hPa</span>
    <span style="--c:${C.pop}">Chance of precipitation %</span><span style="--c:${C.rain}">Rain mm</span><span style="--c:${C.snow}">Snow cm</span><span style="--c:${C.wind}">Wind km/h</span>
  </div>
  <div class="src"></div>
</div>`);
    // her panel: this page's own origin when it is her panel's (NINA_PANEL), else her panel beside the host (Home
    // Assistant's dashboards on 8123, as the other cards find it); https: the tailnet's serve (nina-port.js panelOf)
    this.panel = panelOf(this.c);
  }
  connectedCallback() {
    if (this.listening) return;
    this.listening = true;
    const s = stream(this.panel);
    s.addEventListener("ev", (m) => { const e = JSON.parse(m.data); if (e.ev === "weather_series") this.take(e); });
    s.addEventListener("up", () => this.ask());
    this.ask();
    this.every = setInterval(() => this.ask(), 30 * 60 * 1000); // Met.no's data is kept by her panel until it expires
  }
  disconnectedCallback() { clearInterval(this.every); }
  getCardSize() { return 8; }
  ask() {
    port(this.panel).act("weather_series", "").then((r) => { if (r?.error && !this.data) this.msg(r.error); }).catch(() => { if (!this.data) this.msg("her panel is not reachable"); });
  }
  msg(t) { const m = this.root.querySelector(".msg"); m.hidden = false; m.textContent = t; }
  take(e) {
    const hs = (e.hours || []).map((h) => ({ ...h, ms: Date.parse(h.t) })).filter((h) => !isNaN(h.ms));
    if (!hs.length) return this.msg("no forecast in Met.no's answer");
    this.data = { hs, lat: e.lat, lon: e.lon, source: e.source || "MET Norway" };
    this.root.querySelector(".msg").hidden = true;
    this.root.querySelector(".chart").hidden = false;
    this.root.querySelector(".legend").hidden = false;
    this.root.querySelector(".src").textContent = `Forecast: ${this.data.source}. Hourly for the next days, then in six-hour steps (the fainter part).`;
    this.draw();
  }

  // the days: name, high | low, the symbol around noon, the rain
  days(hs) {
    const out = [], by = {};
    for (const h of hs) {
      const d = new Date(h.ms), k = `${d.getFullYear()}-${d.getMonth()}-${d.getDate()}`;
      let day = by[k];
      if (!day) { day = by[k] = { start: new Date(d.getFullYear(), d.getMonth(), d.getDate()).getTime(), hi: -Infinity, lo: Infinity, rain: 0, sym: "", noonDist: 99 }; out.push(day); }
      day.hi = Math.max(day.hi, h.temp); day.lo = Math.min(day.lo, h.temp);
      if (h.rain != null) day.rain += h.rain;
      if (h.snow) day.snow = (day.snow || 0) + h.snow;
      if (h.pop != null) day.pop = Math.max(day.pop ?? 0, h.pop);
      const dist = Math.abs(d.getHours() + (h.h === 6 ? 3 : 0) - 13);
      if (h.sym && dist < day.noonDist) { day.sym = h.sym; day.noonDist = dist; }
    }
    return out;
  }

  draw() {
    const { hs, lat, lon } = this.data, pxh = this.c.px_per_hour;
    const t0 = hs[0].ms, t1 = hs[hs.length - 1].ms + (hs[hs.length - 1].h || 1) * 36e5;
    const W = Math.round((t1 - t0) / 36e5 * pxh), X = (ms) => (ms - t0) / 36e5 * pxh;
    const { STRIP, GAP, PA, PB, PC } = { STRIP: 74, GAP: 12, PA: 156, PB: 116, PC: 76, ...this.c.heights }, H = STRIP + PA + PB + PC + GAP * 3 + 14;
    const yA = STRIP + GAP, yB = yA + PA + GAP, yC = yB + PB + GAP;
    const six = hs.find((h) => h.h === 6); // where Met.no turns to six-hour steps
    // scales
    const temps = hs.flatMap((h) => [h.temp, h.feels, h.dew].filter((v) => v != null));
    let tLo = Math.floor(Math.min(...temps) - 1), tHi = Math.ceil(Math.max(...temps) + 1);
    if (tHi - tLo < 6) tHi = tLo + 6;
    const step = [1, 2, 5, 10].find((k) => (tHi - tLo) / k <= 5) || 10; // five or six labels
    tLo = Math.floor(tLo / step) * step; tHi = Math.ceil(tHi / step) * step;
    const yT = (v) => yA + PA - (v - tLo) / (tHi - tLo) * PA;
    const pres = hs.map((h) => h.pres).filter((v) => v != null);
    const pLo = pres.length ? Math.floor(Math.min(...pres) / 5) * 5 - 5 : 990, pHi = pres.length ? Math.ceil(Math.max(...pres) / 5) * 5 + 5 : 1040;
    const yP = (v) => yB + PB - (v - pLo) / (pHi - pLo) * PB, yPct = (v) => yB + PB - v / 100 * PB;
    const rainMax = Math.max(1, ...hs.map((h) => Math.max(h.rain || 0, h.snow || 0) / (h.h || 1)));
    const winds = hs.map((h) => h.wind).filter((v) => v != null).map(kmh);
    const wMax = Math.max(10, Math.ceil(Math.max(0, ...winds) / 10) * 10);
    const yW = (v) => yC + PC - v / wMax * (PC - 6), yR = (mmh) => yC + PC - mmh / rainMax * (PC - 6);

    const el = (tag, attrs, parent) => { const n = document.createElementNS(SVGNS, tag); for (const k in attrs) n.setAttribute(k, attrs[k]); (parent || svg).appendChild(n); return n; };
    const svg = document.createElementNS(SVGNS, "svg");
    svg.setAttribute("width", W); svg.setAttribute("height", H); svg.style.display = "block";
    // the days and the graphs see-through over a light veil: the picture behind them seen, the lines and numbers read (the
    // user, 2026-12-02: "not transparent enough, I cannot see the background picture")
    // (the card's one veil is behind the svg: no second one here)

    // night bands (from the sun at her place) and day lines
    const days = this.days(hs);
    for (let i = -1; i <= days.length; i++) {
      const day = new Date(t0); day.setHours(0, 0, 0, 0); day.setDate(day.getDate() + i);
      const nextDay = new Date(day); nextDay.setDate(day.getDate() + 1);
      const s = lat != null && lon != null ? sunTimes(day, lat, lon) : { rise: day.getTime() + 7 * 36e5, set: day.getTime() + 17 * 36e5 };
      const s2 = lat != null && lon != null ? sunTimes(nextDay, lat, lon) : { rise: nextDay.getTime() + 7 * 36e5 };
      if (!s || !s2) continue;
      const a = Math.max(X(s.set), 0), b = Math.min(X(s2.rise), W);
      if (b > a) for (const [y, h] of [[yA, PA], [yB, PB], [yC, PC]]) el("rect", { x: a, y, width: b - a, height: h, fill: C.night });
      const x = X(nextDay.getTime());
      if (x > 0 && x < W) el("line", { x1: x, y1: 0, x2: x, y2: H, stroke: "rgba(255,255,255,.13)" });
    }
    // the strip of days
    days.forEach((d) => {
      const x0 = Math.max(0, X(d.start)), x1 = Math.min(W, X(d.start + 864e5)), w = x1 - x0;
      if (w < 30) return;
      const cx = (x0 + x1) / 2, date = new Date(d.start);
      const name = el("text", { x: cx, y: 13, "text-anchor": "middle" }); name.textContent = date.toLocaleDateString([], { weekday: "short", day: "numeric" });
      name.style.fill = "#f3eee8"; name.style.fontWeight = "500";
      const hl = el("text", { x: cx, y: 27, "text-anchor": "middle" });
      hl.innerHTML = `<tspan style="fill:${C.temp}">${f0(d.hi)}°</tspan><tspan> | </tspan><tspan style="fill:${C.zero}">${f0(d.lo)}°</tspan>`;
      const g = el("g", { transform: `translate(${cx - 14} 31)` }); g.innerHTML = icon(d.sym, 28).replace(/^<svg[^>]*>|<\/svg>$/g, "").replace(/^/, '<g transform="scale(1.1667)">') + "</g>";
      const r = el("text", { x: cx, y: 70, "text-anchor": "middle" });
      r.textContent = (d.snow >= 0.1 ? `${f1(d.snow)} cm snow` : `${f1(d.rain)} mm`) + (d.pop != null ? ` · ${f0(d.pop)}%` : "");
      r.style.fill = d.rain >= 0.1 || d.snow >= 0.1 ? C.sum : C.axis;
    });
    // grids
    for (let v = tLo; v <= tHi; v += step) el("line", { x1: 0, x2: W, y1: yT(v), y2: yT(v), stroke: v === 0 ? C.zero : C.grid, "stroke-dasharray": v === 0 ? "4 4" : "" });
    for (const v of [25, 50, 75]) el("line", { x1: 0, x2: W, y1: yPct(v), y2: yPct(v), stroke: C.grid });
    el("line", { x1: 0, x2: W, y1: yC + PC, y2: yC + PC, stroke: C.grid });

    // lines (a gap where a value is missing)
    const path = (get, y) => { let d = "", on = false; for (const h of hs) { const v = get(h); if (v == null) { on = false; continue; } d += `${on ? "L" : "M"}${X(h.ms).toFixed(1)} ${y(v).toFixed(1)}`; on = true; } return d; };
    const area = (get, y, base) => { let d = "", run = []; const flush = () => { if (run.length > 1) d += `M${run[0][0]} ${base}` + run.map(([x, yy]) => `L${x} ${yy}`).join("") + `L${run[run.length - 1][0]} ${base}Z`; run = []; };
      for (const h of hs) { const v = get(h); if (v == null) { flush(); continue; } run.push([X(h.ms).toFixed(1), y(v).toFixed(1)]); } flush(); return d; };
    // the sky: clouds (all; low ones darker under), humidity, pressure
    el("path", { d: area((h) => h.cloud, yPct, yB + PB), fill: C.cloud });
    el("path", { d: area((h) => h.low, yPct, yB + PB), fill: C.low });
    // the chance of precipitation (Open-Meteo's where Met.no gives none): a blue area, as Weather Underground draws it
    el("path", { d: area((h) => h.pop, yPct, yB + PB), fill: C.pop, opacity: 0.45 });
    el("path", { d: path((h) => h.pop, yPct), fill: "none", stroke: C.pop, "stroke-width": 1.2 });
    el("path", { d: path((h) => h.hum, yPct), fill: "none", stroke: C.hum, "stroke-width": 1.4 });
    el("path", { d: path((h) => h.pres, yP), fill: "none", stroke: C.pres, "stroke-width": 1.6 });
    // the temperature
    el("path", { d: path((h) => h.dew, yT), fill: "none", stroke: C.dew, "stroke-width": 1.5 });
    el("path", { d: path((h) => (Math.abs(h.feels - h.temp) >= 0.5 ? h.feels : null), yT), fill: "none", stroke: C.feels, "stroke-width": 1.5 });
    el("path", { d: path((h) => h.temp, yT), fill: "none", stroke: C.temp, "stroke-width": 2.2, "stroke-linejoin": "round" });
    // rain (bars over their own hours: one or six) and its running total; wind with where it blows to
    let sum = 0; const total = [];
    for (const h of hs) {
      if (h.rain == null) continue;
      const span = (h.h || 1) * pxh, perHour = h.rain / (h.h || 1);
      if (h.rain > 0) el("rect", { x: X(h.ms) + 0.5, y: yR(perHour), width: Math.max(1, span - 1), height: yC + PC - yR(perHour), fill: C.rain, opacity: 0.85 });
      sum += h.rain; total.push([X(h.ms) + span, sum]);
    }
    for (const h of hs) { // snowfall (cm over the step), white bars on the rain's scale
      if (!h.snow) continue;
      const span = (h.h || 1) * pxh, perHour = h.snow / (h.h || 1);
      el("rect", { x: X(h.ms) + 0.5, y: yR(perHour), width: Math.max(1, span - 1), height: yC + PC - yR(perHour), fill: C.snow, opacity: 0.75 });
    }
    if (sum > 0) el("path", { d: total.map(([x, v], i) => `${i ? "L" : "M"}${x.toFixed(1)} ${(yC + PC - v / Math.max(sum, rainMax) * (PC - 6)).toFixed(1)}`).join(""), fill: "none", stroke: C.sum, "stroke-width": 1, "stroke-dasharray": "3 2" });
    el("path", { d: path((h) => (h.wind == null ? null : kmh(h.wind)), yW), fill: "none", stroke: C.wind, "stroke-width": 1.6 });
    hs.forEach((h, i) => {
      if (h.wind == null || h.dir == null || (h.h !== 6 && i % 3)) return;
      const x = X(h.ms), y = yW(kmh(h.wind));
      el("path", { d: "M0 -4L3 3L0 1.5L-3 3Z", fill: C.wind, transform: `translate(${x.toFixed(1)} ${y.toFixed(1)}) rotate(${(h.dir + 180) % 360})` });
    });
    // the six-hour part, fainter; and now
    if (six) el("rect", { x: X(six.ms), y: STRIP, width: W - X(six.ms), height: H - STRIP, fill: "rgba(22,19,18,.38)" });
    const nowX = X(Date.now());
    if (nowX >= 0 && nowX <= W) el("line", { x1: nowX, x2: nowX, y1: STRIP, y2: H, stroke: "rgba(255,255,255,.35)" });
    const cur = el("line", { x1: 0, x2: 0, y1: STRIP - 4, y2: H, stroke: C.now, "stroke-width": 1.2 });
    // the values where the cursor crosses each line, as labels on the chart (Weather Underground's way, the user,
    // 2026-12-02): each series its own colour, the labels of a panel kept apart, beside the line on the side with room
    this.marks = { g: el("g", { "pointer-events": "none" }), W, timeY: [yA + 8, yC + PC + 7], panels: [
      { top: yA + 18, bottom: yA + PA, items: [
        [(h) => h.temp, yT, C.temp, (v) => `${f0(v)}°`, "#fff"],
        [(h) => (Math.abs(h.feels - h.temp) >= 0.5 ? h.feels : null), yT, C.feels, (v) => `${f0(v)}°`, "#fff"],
        [(h) => h.dew, yT, C.dew, (v) => `${f0(v)}°`, "#fff"]] },
      { top: yB, bottom: yB + PB, items: [
        [(h) => h.pres, yP, C.pres, (v) => `${Math.round(v).toLocaleString()} hPa`, "#111"],
        [(h) => h.hum, yPct, C.hum, (v) => `${f0(v)}%`, "#111"],
        [(h) => h.cloud, yPct, "#c8ccd2", (v) => `${f0(v)}%`, "#111"],
        [(h) => h.pop, yPct, C.pop, (v) => `${f0(v)}% rain`, "#fff"]] },
      { top: yC, bottom: yC + PC, items: [
        [(h) => (h.wind == null ? null : kmh(h.wind)), yW, C.wind, (v) => `${f0(v)} km/h`, "#fff"],
        [(h) => (h.rain ? h.rain / (h.h || 1) : null), yR, C.rain, (v) => `${f1(v)} mm/h`, "#fff"],
        [(h) => (h.snow ? h.snow / (h.h || 1) : null), yR, C.snow, (v) => `${f1(v)} cm/h snow`, "#111"]] }] };

    // the axes, fixed while the chart scrolls
    const axis = (box, side, ticks) => {
      const a = document.createElementNS(SVGNS, "svg"); a.setAttribute("width", side === "r" ? 36 : 30); a.setAttribute("height", H); a.style.display = "block";
      for (const [y, label, col] of ticks) { const t = document.createElementNS(SVGNS, "text"); t.setAttribute("x", side === "r" ? 3 : 27); t.setAttribute("y", y + 3.5);
        t.setAttribute("text-anchor", side === "r" ? "start" : "end"); t.textContent = label; if (col) t.style.fill = col; a.appendChild(t); }
      box.replaceChildren(a);
    };
    const lt = []; for (let v = tLo; v <= tHi; v += step) lt.push([yT(v), `${f0(v)}°`]);
    for (const v of [0, 50, 100]) lt.push([yPct(v), `${v}%`]);
    lt.push([yW(wMax), `${wMax}`, C.wind], [yC + PC, "0"]);
    axis(this.root.querySelector(".ax.l"), "l", lt);
    const rt = []; for (let v = pLo; v <= pHi; v += Math.max(5, Math.round((pHi - pLo) / 4 / 5) * 5)) rt.push([yP(v), `${v}`, C.pres]);
    // the rain scale's top only where the forecast reaches it: it read "1.0 mm" with 0.2 mm in ten days, the scale's
    // floor (1 mm an hour) taken for an amount (the user, 2026-12-02); the amounts are the days' and the cursor's
    if (rainMax > 1) rt.push([yR(rainMax), `${f1(rainMax)}mm`, C.rain]);
    axis(this.root.querySelector(".ax.r"), "r", rt);

    const box = this.root.querySelector(".scroll");
    const keep = box.scrollLeft;
    box.replaceChildren(svg);
    if (!this.placed) { box.scrollLeft = Math.max(0, nowX - 40); this.placed = true; } else box.scrollLeft = keep;

    // the cursor: a touch, a click or a drag puts it on the nearest time; it reads that time
    const at = (clientX) => {
      const r = svg.getBoundingClientRect(), x = clientX - r.left;
      let best = hs[0], bd = Infinity;
      for (const h of hs) { const d = Math.abs(X(h.ms) - x); if (d < bd) { bd = d; best = h; } }
      this.point(best, X(best.ms), cur);
    };
    let down = false;
    svg.addEventListener("pointerdown", (e) => { down = true; at(e.clientX); });
    svg.addEventListener("pointermove", (e) => { if (down || e.pointerType === "mouse") at(e.clientX); });
    window.addEventListener("pointerup", () => { down = false; });
    svg.addEventListener("touchstart", (e) => at(e.touches[0].clientX), { passive: true }); // old WebViews without pointer events
    const first = hs.find((h) => h.ms + (h.h || 1) * 36e5 > Date.now()) || hs[0];
    this.point(first, X(first.ms), cur);
    this.summary(hs, days[0]);
  }

  point(h, x, cur) {
    cur.setAttribute("x1", x); cur.setAttribute("x2", x);
    const d = new Date(h.ms), hm = (t) => t.toLocaleTimeString([], { hour: "2-digit", minute: "2-digit", hourCycle: "h23" });
    const when = d.toLocaleDateString([], { weekday: "short", day: "numeric" }) + " " + hm(d) + (h.h === 6 ? "–" + hm(new Date(h.ms + 6 * 36e5)) : "");
    this.labels(h, x, when);
  }

  // the labels at the cursor: per panel, sorted by height and pushed apart so none covers another, inside the panel
  labels(h, x, when) {
    const m = this.marks; if (!m) return;
    const { g, W } = m, LH = 15, gap = 2;
    g.replaceChildren();
    // the time, on the line at the chart's top and at its bottom (in sight whichever end is scrolled to), kept in sight sideways
    const box0 = this.root.querySelector(".scroll"), lo = box0 ? box0.scrollLeft : 0, hi = box0 && box0.clientWidth ? lo + box0.clientWidth : W;
    for (const y of m.timeY) {
      const t = document.createElementNS(SVGNS, "text"); t.textContent = when;
      t.setAttribute("y", (y + 4).toFixed(1)); t.style.fill = "#14100e"; t.style.fontWeight = "600"; t.style.fontSize = "11px";
      const r = document.createElementNS(SVGNS, "rect"); r.setAttribute("rx", 3); r.setAttribute("height", 15); r.setAttribute("y", (y - 7.5).toFixed(1)); r.setAttribute("fill", "#f3eee8");
      g.append(r, t);
      const w = (t.getComputedTextLength() || when.length * 6.6) + 10, x0 = Math.min(Math.max(x - w / 2, lo + 2), Math.min(W, hi) - w - 2);
      r.setAttribute("x", x0.toFixed(1)); r.setAttribute("width", w.toFixed(1)); t.setAttribute("x", (x0 + 5).toFixed(1));
    }
    const box = this.root.querySelector(".scroll"), seen = box && box.clientWidth ? box.scrollLeft + box.clientWidth : W;
    const right = x + 80 < Math.min(W, seen); // beside the line, on the side with room in sight
    for (const p of m.panels) {
      const ls = p.items.map(([get, y, bg, fmt, fg]) => { const v = get(h); return v == null ? null : { y: y(v), text: fmt(v), bg, fg }; }).filter(Boolean)
        .sort((a, b) => a.y - b.y);
      for (let i = 0; i < ls.length; i++) ls[i].y = Math.max(ls[i].y, p.top + LH / 2, i ? ls[i - 1].y + LH + gap : -Infinity);
      for (let i = ls.length - 1; i >= 0; i--) ls[i].y = Math.min(ls[i].y, p.bottom - LH / 2, i < ls.length - 1 ? ls[i + 1].y - LH - gap : Infinity);
      for (const l of ls) {
        const t = document.createElementNS(SVGNS, "text"); t.textContent = l.text;
        t.setAttribute("y", (l.y + 3.5).toFixed(1)); t.style.fill = l.fg; t.style.fontWeight = "600"; t.style.fontSize = "11px";
        const r = document.createElementNS(SVGNS, "rect"); r.setAttribute("rx", 3); r.setAttribute("height", LH); r.setAttribute("y", (l.y - LH / 2).toFixed(1));
        r.setAttribute("fill", l.bg); r.setAttribute("opacity", ".92");
        g.append(r, t);
        const w = (t.getComputedTextLength() || l.text.length * 6.6) + 10, x0 = right ? x + 6 : x - 6 - w;
        r.setAttribute("x", x0.toFixed(1)); r.setAttribute("width", w.toFixed(1)); t.setAttribute("x", (x0 + 5).toFixed(1));
      }
    }
  }

  summary(hs, today) {
    const now = hs.find((h) => h.ms + (h.h || 1) * 36e5 > Date.now()) || hs[0];
    this.root.querySelector(".now .ic").innerHTML = icon(now.sym, 44);
    this.root.querySelector(".now .big").textContent = `${f0(now.temp)}°`;
    this.root.querySelector(".now .what b").textContent = cond(now.sym) + (Math.abs(now.feels - now.temp) >= 1 ? ` · feels ${f0(now.feels)}°` : "");
    const bits = [`today ${f0(today.lo)}° to ${f0(today.hi)}°`];
    bits.push(today.rain >= 0.1 ? `${f1(today.rain)} mm of rain` : "no rain");
    if (now.wind != null) bits.push(`wind ${f0(kmh(now.wind))} km/h${now.dir != null ? " from the " + compass(now.dir) : ""}`);
    this.root.querySelector(".now .what span").textContent = bits.join(" · ");
  }
}
if (!customElements.get("nina-weather-card")) customElements.define("nina-weather-card", NinaWeatherCard);
