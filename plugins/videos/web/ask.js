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

// kept: what stays said when the player is loaded once more. "Does not answer" stays until a player answers, whoever
// loads it again: the beat, or a press that found it stuck (2 January 2027, offline: a press cleared it, and the page
// stood black with a pause button and no word for 15 s). Any other trouble was about the player that goes.
export function kept(trouble) {
    return trouble === Deaf ? Deaf : ""
}

// saying: the line for `trouble`, while a player asks again (asking) or none can.
export function saying(trouble, asking) {
    return trouble === Deaf && !asking ? Retry : trouble
}

// cardLook: Home's card, the button and the line, while it is pressed (goes) and the car lets films be shown. While
// YouTube does not answer and nothing plays, it is neither "pause" nor "loading…": nothing loads and nothing plays (2
// January 2027, offline: a press gave a pause button and "loading…" on Home, and the line that said why was gone). Its
// button then asks once more. loading: the page's own reading (a press, a wish) before any answer.
export function cardLook(goes, loading, trouble, playing, line) {
    const deaf = trouble === Deaf && !playing
    return {act: goes && !deaf ? "pause" : "play", line: !deaf && loading ? "loading…" : line}
}

// reloaded: what is said while a stuck player is loaded once more. After a press it did not answer (pressed), that it
// does not answer, at once (2 January 2027, offline: each press within its first 15 s loaded it again and put the line
// off by 15 s more: a black page with a pause button and no word for half a minute); else what is kept.
export function reloaded(trouble, pressed) {
    return pressed ? Deaf : kept(trouble)
}
