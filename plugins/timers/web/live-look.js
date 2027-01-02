// Nina Live's cards in the car's two palettes (ivx-docs IVX-HMI-DAY v0.1 §4): Live's files (live/) are hers, not a byte changed,
// with their own colours for her dark page. This is put over them from outside, in the one way her page has for it (nina-ui.js:
// "her page may change it (sheet.replaceSync), every card follows"): rules added to her sheet, which every card of hers adopts first.
// They are written in the car's variables (ivi-core/web/ivx.js: --ivx-bg, --ivx-text …), which ivx.js sets for the mode on the page's
// root and which reach into every card: so the same rules hold in day and in night, and the mode changes nothing here. A card's own
// sheet comes after hers: hence !important where its words or grounds would not be read on the other ground; where a card's own
// control is whole in itself (its own fill and its own words), it stays. When Live's markup moves, this breaks: //tests/node-plugin:settings_page_test and
// agenda_page_test measure the contrast of the main text in both modes, and keep a picture of each.
//
// The same file is in every plugin whose page shows Live's cards (settings, agenda, timers, web_radio, weather, videos);
// tests/theme/theme_test.py keeps the copies the same.
//
//   import("./live-look.js").then(({dress}) => dress(sheet))     sheet: Live's (nina-ui.js `sheet`, or window.Nina.ui.sheet)
//   dress(sheet, {picture: true})     on a page that keeps its picture (plugin.yaml, view.scene): its words are light on it
const veil = share => `color-mix(in srgb, var(--ivx-bg) ${share}%, transparent)`
export const Rules = `
  ha-card { color: var(--ivx-text) !important; background-color: var(--ivx-bg);   /* a page that lets IVI Core's picture through keeps its own */
            --primary-text-color: var(--ivx-text); --secondary-text-color: var(--ivx-muted); --state-icon-color: var(--ivx-text);
            --divider-color: var(--ivx-line); scrollbar-color: var(--ivx-muted) transparent !important; }
  .bg { display: none !important; }      /* the picture, where a page has one, is IVI Core's (Frame.qml), behind the whole page */
  .bg::after { background: none !important; }
  .icon, .head .hb, .head a.open, .head button.close, button.ghost, .dndspan button.day, .mbtns button, .rfind button, .rhead .rclear
    { background: var(--ivx-surface) !important; color: var(--ivx-text) !important; }
  .icon.mark, ha-card.expandable .icon:hover, .head .hb:hover { background: var(--ivx-accent) !important; color: var(--ivx-accent-text) !important; }
  .title, .item .what b, h4 { color: var(--ivx-text) !important; }
  .sub, .row label, .item .what div, .note, .item .when, .empty, .head .label { color: var(--ivx-muted) !important; opacity: 1 !important; }
  .mk .n div, .pl .what div, .br > summary .n div, .br > summary .tally, .set label small, .set .help, .m .t   /* the plugins' card, a plugin's settings */
    { color: var(--ivx-muted) !important; }
  .set label { color: var(--ivx-text) !important; } .pl, .br { border-bottom-color: var(--ivx-line) !important; }
  input, select, .dndspan input[type=time], .rfind input { color: var(--ivx-text) !important; background-color: var(--ivx-surface) !important;
    border-color: var(--ivx-muted) !important; color-scheme: inherit !important; }
  select option { color: var(--ivx-text) !important; background: var(--ivx-surface) !important; }
  select { background-image: linear-gradient(45deg, transparent 50%, var(--ivx-text) 50%), linear-gradient(135deg, var(--ivx-text) 50%, transparent 50%) !important;
           background-position: right 17px center, right 11px center !important; background-size: 6px 6px, 6px 6px !important; }   /* her arrow, in the words' colour */
  input[type=radio], input[type=range] { accent-color: var(--ivx-accent) !important; }
  button { background: var(--ivx-accent); color: var(--ivx-accent-text); font-weight: 600; }   /* as hers: a card's own button stays its own */
  .pill.open, .mbtns button.on, .mbtns button.play, .vl.stations .st.on, .vl.routines button.sw-on
    { background: var(--ivx-accent) !important; color: var(--ivx-accent-text) !important; font-weight: 600; }
  button.switch, input[type=checkbox] { background: radial-gradient(circle, var(--ivx-accent-text) 7.5px, transparent 8px) 0 0 / 22px 22px no-repeat,
    var(--ivx-muted) !important; }
  button.switch.on, input[type=checkbox]:checked { background-position: 16px 0 !important; background-color: var(--ivx-accent) !important; }
  button.switch:focus-visible, input[type=checkbox]:focus-visible, button:focus-visible { outline-color: var(--ivx-link) !important; }
  .dndspan button.day[aria-pressed=true] { background: var(--ivx-muted) !important; color: var(--ivx-bg) !important; }
  .item { border-bottom-color: var(--ivx-line) !important; }
  .pill { background: var(--ivx-surface) !important; color: var(--ivx-text) !important; }
  .pill.ruled, .pill.ok { background: transparent !important; color: var(--ivx-text) !important; box-shadow: inset 0 0 0 1.5px var(--ivx-green); }
  .warn, .note.err, ha-card.alert .title, .vl.routines .w.err, .vl.timers .left { color: var(--ivx-warn) !important; }
  .item.over { background: color-mix(in srgb, var(--ivx-red) 45%, transparent) !important; }
  .rwarn { background: var(--ivx-red) !important; color: var(--ivx-accent-text) !important; font-weight: 600; }
  .vl.stations .st, .vl.routines li, .vl.coming li, .vl.timers li, .vl.routines button { color: var(--ivx-text) !important; }
  .vl.routines li.off .txt { color: var(--ivx-muted) !important; opacity: 1 !important; }   /* off: its switch and muted words say it, and they are read */
  .vl.routines .w { opacity: 1 !important; } .vl.routines li.off .n { font-weight: 400 !important; }   /* hers fades the second line: 4.08:1 at night */
  .vl.stations .fav { color: var(--ivx-text) !important; } .vl.stations .fav.on { color: var(--ivx-yellow) !important; }
  .vl.routines button.rm.sure { background: var(--ivx-red) !important; color: var(--ivx-accent-text) !important; }
  .wx { color: var(--ivx-text) !important; background: none !important; text-shadow: none !important; }`

// A page has the ground of all of them, the palette's, as Home (the owner, 29 December 2026: a picture diverts the attention in a car):
// a thing of a list is a card there as Home's are, the ground and a thin line around it, and no word has a shadow.
export const Plain = `
  ha-card { background: none !important; } ha-card * { text-shadow: none !important; }
  .vl.stations .st, .vl.routines li, .vl.coming li, .vl.timers li, .vl.routines button
    { background: var(--ivx-bg) !important; border: 1px solid var(--ivx-line) !important; }`

// The pages that keep their picture. It is shown whole: nothing of ours, and none of Live's darkening, over it (the owner, 28 December
// 2026: "defacing, just hiding stuff, it doesn't help"). Words on it are light with a dark halo, by day and night alike, as Live's own
// cards have them; what has a fill of its own (a row, a field, a button) keeps the mode's, copied on the card before they change.
export const Pictured = `
  :host { --live-text: var(--ivx-text); --live-muted: var(--ivx-muted); --live-shadow: var(--ivx-shadow); }
  ha-card { background: none !important; }
  ha-card { --ivx-text: var(--ivx-accent-text); --ivx-muted: color-mix(in srgb, var(--ivx-accent-text) 82%, transparent);
    --ivx-shadow: rgba(0, 0, 0, .65); }
  ha-card :is(input, select, button, .icon, .head .hb, .head a.open, .vl.stations .st, .vl.routines li, .vl.coming li,
    .vl.timers li, .item.over, .rwarn, ivx-choice) { --ivx-text: var(--live-text); --ivx-muted: var(--live-muted); --ivx-shadow: var(--live-shadow); }
  ha-card * { text-shadow: 0 1px 3px var(--ivx-shadow), 0 0 8px var(--ivx-shadow) !important; }
  button, button *, .rwarn { text-shadow: none !important; }   /* words on a fill of their own: a halo of the ground only blurs them */
  .vl.stations .st, .vl.routines li, .vl.coming li, .vl.timers li, .vl.routines button
    { background: ${veil(70)} !important; border-color: var(--ivx-line) !important; }`

let dressed = null
export function dress(sheet, {picture = false} = {}) {
    if (dressed === sheet) return
    dressed = sheet
    const ours = new CSSStyleSheet()
    ours.replaceSync(Rules + (picture ? Pictured : Plain))
    for (const rule of ours.cssRules) sheet.insertRule(rule.cssText, sheet.cssRules.length)
}
