// A player that does not answer (YouTube out of reach): said after a while, and asked again while it is said, so that it
// comes back by itself when the internet does (31 December, the Pi: it said so for 15 minutes after the internet was back).
export const Deaf = "YouTube does not answer"
// Said instead while no player of it can ask again (none, or put away: on Home, folded): what helps (revisor, 1 Jan 2027)
export const Retry = "YouTube did not answer: press play to try again"
export const First = 15000  // not answered this long after loading: it is said
export const Again = 30000  // said this long: the player is loaded once more, and it stays said until it answers

// unanswered: what a player that has not answered asks for now: "" nothing, "say" say it, "reload" load it once more.
// begun: when it was loaded; trouble: what is said now.
export function unanswered(now, begun, trouble) {
    if (now - begun <= First) return ""
    if (!trouble) return "say"
    return trouble === Deaf && now - begun > First + Again ? "reload" : ""
}

// saying: the line for `trouble`, while a player asks again (asking) or none can.
export function saying(trouble, asking) {
    return trouble === Deaf && !asking ? Retry : trouble
}
