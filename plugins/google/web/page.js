// Whether the person's Google account works in the car. The calendar and the tasks themselves are Agenda's to show.
const at = id => document.getElementById(id)

const account = {
    "no sign-in": "Nobody is signed in to Google in this car.",
    off: "Google is signed in, and none of its services is used.",
    "not granted": "The sign-in allows neither the calendar nor the tasks.",
    asking: "Asking Google…",
    well: "Google is signed in and answers.",
    unreachable: "Google cannot be reached now. What was read before stays.",
    refused: "Google answers, but does not give everything.",
    ended: "The Google sign-in has ended. Sign in again.",
}
const service = {
    "no sign-in": "not signed in", off: "not used", "not granted": "not allowed by the sign-in", asking: "asking…",
    unreachable: "cannot be reached", refused: "refused by Google", ended: "the sign-in has ended",
}
const read = (s, one, many) => {
    if (!s) return ""
    const words = [s.phase === "well" ? `${s.count} ${s.count === 1 ? one : many}` : service[s.phase]]
    if (s.minutes_ago !== undefined) words.push(s.minutes_ago < 1 ? "read just now" : `read ${s.minutes_ago} min ago`)
    return words.join(", ")
}

ivx.addEventListener("state", () => {
    const s = ivx.state
    at("line").textContent = ivx.available ? account[s.phase] ?? "" : "Google's part of the car does not answer."
    at("calendar").textContent = read(s.calendar, "event in the next month", "events in the next month")
    at("tasks").textContent = read(s.tasks, "open task", "open tasks")
    at("again").hidden = s.phase === "no sign-in"
    at("again").disabled = !ivx.available
})
at("again").onclick = () => ivx.call("again").catch(() => {})
