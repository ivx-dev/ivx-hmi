# The lines between a dial and the unit

Version 1. A dial is a serial port on USB. Each side says short lines of text, and each line stands alone. Both ends read and
write them by one file, [`firmware/dial/Protocol.h`](firmware/dial/Protocol.h).

- A line ends with `\n`; a `\r` before it is nothing. It has at most 80 bytes without its end.
- Its words have one space between them, and all small letters. A number is whole and has no sign, up to 4294967295, where
  nothing else is said.
- **A line that is broken, too long or unknown changes nothing**, on either side, and is not answered.
- There is no sum to check: USB checks what it carries and gives it again. A line may be cut only where a port is opened in the middle
  of it, so the unit begins with an empty line.

## From the dial

| Line | |
|---|---|
| `hello 1 0.1.0 dial-0200000000aa` | the protocol, the firmware's version (at most 16 of `a-z 0-9 . -`) and its name (at most 32 of `a-z 0-9 -`). Once when it starts, and for each `hello` of the unit. |
| `beat 17 81234` | the answer to `beat 17`, and what its clock said when it went out |
| `back 81240` `press 81240` `forward 81240` | one move, and when it was made, by the dial's clock. One line for one notch. |

The dial's clock is in ms from its start, and goes round after 49 days. A name is the board's for good and no other board has
it: the firmware makes it of the chip's own number.

## From the unit

| Line | |
|---|---|
| `hello` | who are you? |
| `beat 17` | each second |
| `side left` `side right` `side none` | which one it is; none: not known, or not used |
| `title Volume` | UTF-8, at most 48 bytes, no control characters; `title` alone: none |
| `words 21.5 C` | the value as a person reads it, as `title`; `words` alone: none, and its number stands there, if it has one |
| `value 21.5 16 28` | a value, and the least and the most it can be. A number has at most six digits before the point and two after it, and may have a minus. `value` alone: none |
| `turns yes` `turns no` | whether a turn does something now; not said: yes |
| `look day` `look night` | the colours |
| `asleep yes` `asleep no` | asleep the screen is dark; its moves are told all the same |

After each `hello` of a dial the unit says all of these anew, then only what changes.

## Who is there

Each second the unit says a beat and the dial answers. Three seconds without a line that means something: the other one is not there. The unit
then asks `hello` each second; the dial shows its own name. Nobody has to be started first.

## How old a move is

**A move that is older than 300 ms is for nothing, wherever it waited.** The dial drops it when it could not be said in
time. The unit counts by the dial's own clock: a beat that was said at T and answered with the clock at c means that the dial's clock
was at c not before T, so a move with the time m is at most (now − T) − (m − c) old. Of the beats the one with the shortest way there and
back is used, with 0.2 ms for each second since (two crystals differ by less). So a move is never taken for younger than it is, and a stall of
either side gives no burst of old notches afterwards. The unit says the time with the move (`made_ms` of ivx's `manifests/dials.art`, by
CLOCK_BOOTTIME), so the same limit holds up to where the System UI takes it. Before the first beat is answered, a few ms after the hello, no move
counts.

## Another version

A dial whose hello has another protocol's number is not used, and the unit's log says so. A line that is new in a later
firmware is unknown to an older unit, which passes over it: a number is changed only when a line here means something else.
