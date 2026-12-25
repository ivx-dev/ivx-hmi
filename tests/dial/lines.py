#!/usr/bin/env python3
"""dial_host --lines, as nina-car's own test drives it: lines.py <run.sh> <dial_host>"""
import json
import subprocess
import sys

VIEW = {"presentation": "where", "session": "one", "activity": "trip", "profile": "ada", "policy": 3, "text": "Where to?"}


class Host:
    def __init__(self):
        self.p = subprocess.Popen(["sh", sys.argv[1], sys.argv[2], "--lines"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.revision = 0
        self.hears({"ready": True})

    def send(self, *lines):  # in one write
        self.p.stdin.write("".join((x if isinstance(x, str) else json.dumps(x)) + "\n" for x in lines))
        self.p.stdin.flush()

    def hears(self, *lines):
        for want in lines:
            got = json.loads(self.p.stdout.readline() or "null")
            if got != want:
                sys.exit(f"line {sys._getframe(1).f_lineno}: {got}, not {want}")

    def view(self, *options, **other):
        self.revision += 1
        return {"view": {**VIEW, "revision": self.revision, "options": [{"id": o, "text": o.title()} for o in options], **other}}

    def end(self):
        self.p.stdin.close()
        rest = self.p.stdout.read()
        if rest or self.p.wait(10):
            sys.exit(f"at the end: {rest!r}, {self.p.returncode}")


def decide(choice, *options, owner="nina", ms=60000, **more):
    return {"decide": {"choice": choice, "owner": owner, "options": options, "for_ms": ms, **more}}


def said(choice, option):
    return {"said": {"choice": choice, "option": option}}


def touch(option):
    return {"touch": {"option": option}}


def face(choice, painted, *options):
    return {"face": {"choice": choice, "painted": painted, "options": list(options)}}


def refused(choice, option, by, reason):
    return {"refused": {"choice": choice, "option": option, "by": by, "reason": reason}}


def taken(choice, option, by):
    return {"admitted": {"choice": choice, "option": option, "by": by}}, {"carried": {"choice": choice, "option": option}}


def opened(choice):
    return {"admitted_choice": {"choice": choice}}


GONE = {"face": None}
h = Host()

# The view first, then the decision; and the other way round.
h.send(h.view("home", "lake"), decide("a", "home", "lake"))
h.hears(opened("a"), face("a", 1, "home", "lake"))
h.send(touch("lake"))
h.hears(*taken("a", "lake", "touch"), GONE)
h.send(decide("b", "home", "work"), h.view("home", "work"))
h.hears(opened("b"), face("b", 2, "home", "work"))
h.send(said("b", "work"))
h.hears(*taken("b", "work", "voice"), GONE)
h.send(h.view("home", "lake", "work"), decide("c", "home", "lake", "work"), {"turn": 1}, {"turn": 5}, {"turn": -1}, {"press": True})
h.hears(opened("c"), face("c", 3, "home", "lake", "work"), *taken("c", "lake", "dial"), GONE)
print("PASS a choice is painted when its view and its decision are there, and taken by touch, by voice and with the dial")

# At one moment by voice and by touch: the first is the only one, whichever it is.
n = 3
for i in range(10):
    for first in ("voice", "touch"):
        n += 1
        c = f"d{n}"
        h.send(h.view("home", "lake"), decide(c, "home", "lake"))
        h.hears(opened(c), face(c, n, "home", "lake"))
        both = [said(c, "home"), touch("lake")]
        h.send(*(both if first == "voice" else both[::-1]))
        if first == "voice":
            h.hears(*taken(c, "home", "voice"), GONE, refused("", "lake", "touch", "not painted"))
        else:
            h.hears(*taken(c, "lake", "touch"), GONE, refused(c, "home", "voice", "no such choice is open"))
print("PASS by voice and by touch at one moment, ten times each way: one is admitted and carried out, once")

# What is not there is not taken.
h.send(touch("home"), {"press": True}, said("a", "home"))
h.hears(refused("", "home", "touch", "not painted"), refused("", "", "dial", "not painted"), refused("a", "home", "voice", "no such choice is open"))
h.send(h.view("home", "lake"), decide("e", "home", "lake"), said("e", "moon"), touch("moon"), said("x", "home"))
h.hears(opened("e"), face("e", n + 1, "home", "lake"), refused("e", "moon", "voice", "no such option"), refused("e", "moon", "touch", "not painted"),
        refused("x", "home", "voice", "no such choice is open"))
h.send(decide("m", "yes", owner="music"), decide("a", "home"), {"closed": {"choice": "a"}}, {"closed": {"choice": "e"}}, decide("e", "home", "lake"))
h.hears({"refused_choice": {"choice": "m", "reason": "another choice is open"}}, {"refused_choice": {"choice": "a", "reason": "offered before"}},
        {"ignored": {"line": "closed", "reason": "not the open choice"}}, GONE, {"refused_choice": {"choice": "e", "reason": "offered before"}})
print("PASS an option that is not there, a choice that is over, another's while one is open: refused, with the reason")

# The options change while the question stands: nothing to touch until it is decided anew.
h.send(h.view("home", "lake"), decide("f", "home", "lake"), h.view("home", "work"), touch("home"), {"press": True})
h.hears(opened("f"), face("f", n + 2, "home", "lake"), GONE, refused("", "home", "touch", "not painted"), refused("", "home", "dial", "not painted"))
h.send(decide("g", "home", "work"))
h.hears(opened("g"), face("g", n + 3, "home", "work"))
h.send(h.view("home", "work"), said("g", "home"))  # as it was, but a newer one: not decided about; her voice needs no face
h.hears(GONE, *taken("g", "home", "voice"))
# Its time is over, with nobody's word.
h.send(h.view("home", "lake"), decide("k", "home", "lake", ms=300))
h.hears(opened("k"), face("k", n + 4, "home", "lake"), GONE)
h.send(said("k", "home"))
h.hears(refused("k", "home", "voice", "expired"))
print("PASS options that change go until they are decided anew, and a choice whose time is over goes by itself")

# A question of Nina's: her core answers, the hand's pick is carried to it.
def carried(choice, option, by):
    return {"carried": {"choice": choice, "option": option, "by": by}}


def chosen(what, choice, option, by):
    return {what: {"choice": choice, "option": option, "by": by}}


n += 4
for i in range(10):
    for hers in ("home", "lake"):  # she took the voice's, or the hand's
        n += 1
        c = f"q{n}"
        h.send(h.view("home", "lake"), decide(c, "home", "lake", answers="owner"))
        h.hears(opened(c), face(c, n, "home", "lake"))
        h.send(touch("lake"), touch("home"), {"press": True}, said(c, "home"))
        h.hears(carried(c, "lake", "touch"), GONE, refused("", "home", "touch", "not painted"), refused("", "home", "dial", "not painted"),
                refused(c, "home", "voice", "its owner hears that itself"))
        h.send(chosen("answered", c, hers, "said" if hers == "home" else "tapped"), {"not_taken": {"choice": c, "option": "lake", "reason": "no question waits"}})
        h.hears(chosen("chosen", c, hers, "said" if hers == "home" else "touch"), {"ignored": {"line": "not_taken", "reason": "nothing of that is on its way"}})
h.send(h.view("home", "lake"), decide("r", "home", "lake", answers="owner"), {"press": True})
h.hears(opened("r"), face("r", n + 1, "home", "lake"), carried("r", "home", "dial"), GONE)
h.send({"not_taken": {"choice": "r", "option": "home", "reason": "ask again"}})
h.hears({"refused": {"choice": "r", "option": "home", "by": "dial", "reason": "ask again", "carried": True}}, face("r", n + 2, "home", "lake"))
h.send(chosen("answered", "r", "lake", "said"))  # by voice alone
h.hears(chosen("chosen", "r", "lake", "said"), GONE)
# Her word for any hand is "tapped": whose it was is said when it is the carried one, and not of another's (her panel elsewhere).
for c, option, by in (("s", "home", "dial"), ("t", "lake", "tapped")):
    n += 1
    h.send(h.view("home", "lake"), decide(c, "home", "lake", answers="owner"), {"press": True}, chosen("answered", c, option, "tapped"))
    h.hears(opened(c), face(c, n + 2, "home", "lake"), carried(c, "home", "dial"), GONE, chosen("chosen", c, option, by))
print("PASS a question of Nina's: a hand's pick is carried and never admitted, what her core says is chosen, and what it does not take may be picked again")

# Never silence.
old = h.view("home", revision=1)
h.send(h.view("home", profile="ben"), h.view("home", policy=4), old, {"view": {"profile": "ada"}}, decide("n"), {"touch": 1}, "junk", {"turn": "x"}, {"what": 1})
h.hears(*({"ignored": {"line": line, "reason": why}} for line, why in (
    ("view", "another profile"), ("view", "another policy"), ("view", "not newer than the view that is there"), ("view", "no presentation"))),
    {"refused_choice": {"choice": "n", "reason": "nothing to choose"}},
    *({"ignored": {"line": line, "reason": "not understood"}} for line in ("touch", "", "turn", "what")))
h.end()
print("PASS a line that cannot be followed is answered; at the end of its input it ends")
