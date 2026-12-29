// The radio's page, opened: Nina Live's Radio card (live/, NOTICE), unchanged, over this car's radio and not her panel. What
// the card asks her panel for (her "view" lines music.now and music.stations; /api/do music, music_play, music_play_id,
// music_search, music_fav) is answered here from the radio's own view (ivx.state, ivx.call list, play, next, stop, like, find, found).
// A station found by its name is one of the radio's from the moment it is played or liked. The
// person's favourites (liked) and the stations played lately are the radio's, kept by its process across starts (a page
// keeps nothing: its profile is off the record): they order the tiles, favourites first, as Live's do.
const Tiles = 12

let stations = []               // the radio's: {id, name, genre, aside}
const favourites = () => ivx.state.liked || []   // station ids, as the radio keeps them
const lately = () => ivx.state.lately || []       // station ids, the last played first
let search = null                // {query, found: [ids]} while a search is shown
let warned = null                // the radio's problem as Live's warning: {at, station, why}

let foundOnes = []               // the last search's: {id, name, genre}
const known = () => [...stations, ...foundOnes.filter(f => !stations.some(s => s.id === f.id))]
const byId = id => known().find(s => s.id === id)
const named = name => {
    const n = String(name || "").trim().toLowerCase()
    return known().find(s => s.name.toLowerCase() === n) || known().find(s => s.id.toLowerCase() === n)
}

// The radio's state in Live's words: what plays and how (music.now), and its stations as tiles (music.stations).
function phase() {
    return ({playing: "playing", starting: "opening", waiting: "opening", paused: "paused"})[ivx.state.state] || "off"
}
function tile(s) {
    const playing = s.id === ivx.state.station && phase() !== "off"
    return {id: s.id, text: s.name, genre: s.genre, playing, recent: lately().includes(s.id), fav: favourites().includes(s.id)}
}
function lines() {
    const on = byId(ivx.state.station)
    const now = {station: on?.name || ivx.state.name || "", state: phase(), prev: byId(ivx.state.before)?.name || "",
                 fav: !!on && favourites().includes(on.id)}
    if (warned) now.warn = warned
    if (search) {
        now.query = search.query
        now.found = search.found.map(id => tile(byId(id)))
    }
    const liked = favourites(), late = lately()
    const order = [...liked, ...late.filter(id => !liked.includes(id)),
                   ...stations.map(s => s.id).filter(id => !liked.includes(id) && !late.includes(id))]
    const items = order.map(byId).filter(s => s && !s.aside).slice(0, Tiles).map(tile)
    return [{key: "music.now", text: now.station, items: [now]}, {key: "music.stations", text: "Stations", items}]
}

// Her panel's stream, as Live's card hears it: "up" when the radio is there, "ev" with her view lines.
const panel = new EventTarget()
const tell = () => panel.dispatchEvent(new MessageEvent("ev", {data: JSON.stringify({ev: "view", lines: lines()})}))

async function play(id) {
    if (!byId(id)) return {error: "music: not one of this car's stations"}
    const answer = await ivx.call("play", {station: id})
    return answer.done ? {ok: true} : {error: "music: " + (answer.problem || "it did not play")}
}
async function favourite(on, name) {
    const s = name.trim() ? named(name) : byId(ivx.state.station)
    if (!s) return {error: "music: not one of this car's stations"}
    return done(await ivx.call("like", {station: s.id, on}))     // the radio's state tells it back
}
// The radio's search has ended: its answer for this name, or nobody's in time.
const searched = query => new Promise(resolve => {
    const look = () => {
        if (ivx.state.query === query && ivx.state.search !== "searching") end(true)
    }
    const end = came => { ivx.removeEventListener("state", look); clearTimeout(late); resolve(came) }
    const late = setTimeout(() => end(false), 30000)
    ivx.addEventListener("state", look)
    look()
})
// A station by its name: the radio looks through its own and asks the directory; when that does not answer, its own are what
// there is. One found plays, as Live's does; several are shown in place of the stations until the search is cleared.
async function find(query) {
    const q = query.trim().toLowerCase()
    if (!q) { search = null; tell(); return {ok: true} }
    const asked = await ivx.call("find", {name: query.trim()})
    if (!asked.done || !await searched(query.trim())) return {error: "music: the search did not end"}
    const offline = ivx.state.search === "offline"
    const found = (await ivx.call("found")).stations || []
    search = null
    foundOnes = found
    tell()
    if (!found.length) return {error: offline ? "music: the directory of stations does not answer" : `music: no station called “${query.trim()}”`}
    if (found.length === 1) { search = null; tell(); return play(found[0].id) }
    search = {query: query.trim(), found: found.map(s => s.id)}
    tell()
    return {ok: true}
}
async function verb(v) {
    if (v === "stop") return done(await ivx.call("stop"))
    if (v === "next") return done(await ivx.call("next"))
    if (v === "prev") return play(ivx.state.before)
    if (v === "again") return play(byId(ivx.state.station) ? ivx.state.station : byId(ivx.state.before) ? ivx.state.before
        : (favourites().find(byId) || stations[0]?.id))
    return {error: "not in this car"}
}
const done = answer => answer.done ? {ok: true} : {error: "music: " + (answer.problem || "the radio refused")}

globalThis.__ninaTransport = {
    stream: () => panel,
    call: async (_, path, body) => {
        if (path === "/api/state") return {facts: {view: {lines: lines()}}}
        if (path !== "/api/do") return {error: "not in this car"}
        const arg = String(body?.arg ?? "")
        switch (body?.action) {
        case "music": return verb(arg)
        case "music_play": { const s = named(arg); return s ? play(s.id) : {error: `music: no station of this car is called “${arg}”`} }
        case "music_play_id": return play(arg)
        case "music_search": return find(arg)
        case "music_fav": { const [on, ...name] = arg.split(" "); return favourite(on === "on", name.join(" ")) }
        }
        return {error: "not in this car"}
    },
    socket: () => { throw new Error("no sound here") },
}

// The radio's problem as Live's warning, for ten minutes. That another source took the sound (a film) is no fault of the station's.
ivx.addEventListener("state", () => {
    const s = ivx.state
    warned = s.problem && s.problem !== "otherSource" ? {at: new Date().toISOString(), station: s.about || s.name || s.station, why: why(s.problem)} : null
    const mine = [...favourites(), ...lately(), s.station].filter(Boolean)     // one that was found is one of them now
    if (ivx.available && (!stations.length || mine.some(id => !stations.some(o => o.id === id)))) list()
    tell()
})
function why(problem) {     // Live's warning reads its words: what a radio of hers says of the same
    return ({playerNotReachable: "player not reachable", playerNoAnswer: "player not reachable", noSuchStation: "not found",
             stoppedPlaying: "stopped", wentQuiet: "went quiet", stoppedAtOnce: "stopped"})[problem] || "no sound"
}

let listing = false
async function list() {
    if (listing) return
    listing = true
    try {
        const answer = await ivx.call("list")
        if (answer.done) { stations = answer.stations || []; tell() }
    } catch { /* asked again at the next state */ } finally { listing = false }
}

await import("./live/nina-icons.js")
await import("./live/nina-domain-card.js")
const {dress} = await import("./live-look.js"), {sheet: hers} = await import("./live/nina-ui.js")
dress(hers)     // Live's cards in the car's palettes, day and night
const card = document.createElement("nina-domain-card")
card.setConfig({scene: "music", title: "Radio", subtitle: "a station, or one found by its name", icon: "mdi:radio",
                view: "^music\\.", empty: "The radio's stations come when it is there."})
// The car has no mute, quieter or louder of the radio's own (the car's volume is the car's): those buttons are not shown.
// The scene behind is the Frame's (Live's card draws its own): so neither Live's picture nor the dark ground under it. Live's card opens large by its icon; here the page is the
// large one.
const car = new CSSStyleSheet()
car.replaceSync(`.mbtns button:is([aria-label="Mute"], [aria-label="Sound on"], [aria-label="Quieter"], [aria-label="Louder"]) { display: none }
    .fold, .bg { display: none } ha-card { background: transparent }
    .title, .sub, .empty, .vl:not(.stations) { text-shadow: 0 1px 3px var(--ivx-shadow), 0 0 8px var(--ivx-shadow) !important }
    /* A station's whole name, on two lines if it must, and its star beside it: two to a row in the left window. */
    .vl.stations { grid-template-columns: repeat(auto-fill, minmax(168px, 1fr)); gap: 8px }
    .vl.stations .st { padding: 9px 12px; justify-content: center } .vl.stations .n { display: -webkit-box; -webkit-box-orient: vertical; -webkit-line-clamp: 2;
        box-sizing: border-box; padding-right: 26px; white-space: normal; line-height: 1.25 } .vl.stations .fav { top: 5px; right: 6px; font-size: 1.25em }`)
// The words stand on that picture. Live's sheets know it by the card's own: an empty one, never seen.
card.shadowRoot.querySelector(".bg").append(document.createElement("img"))
card.shadowRoot.adoptedStyleSheets = [...card.shadowRoot.adoptedStyleSheets, car]
document.querySelector("main").addEventListener("click", event => {
    if (event.composedPath().some(at => at.classList?.contains("icon"))) event.stopImmediatePropagation()
}, true)
// Another name is being typed: the search before it is over. While that stands, Live's card puts its name back into the box at each change.
document.querySelector("main").addEventListener("input", event => {
    if (!search || event.composedPath()[0].value.trim() === search.query) return
    search = null
    tell()
})
// Enter or Find is the end of typing. Live's card gives its box the focus back at each change while somebody types, and the
// car's on-screen keyboard follows the focus: it would come back over what was found.
card.shadowRoot.addEventListener("submit", event => event.target.querySelector("input").blur(), true)
document.querySelector("main").replaceChildren(card)
if (ivx.available) list()
