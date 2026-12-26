#!/usr/bin/env python3
"""Scenes of chance out of the layout's reference model (ivx-docs, design/IVX-HMI/layout-model, HMI 20.11e), for layout_test:
    experience/layout_scenes.py MODEL_FOLDER [SCENES [STEPS [SEED]]] > experience/layout.scenes
A line is an event and what the model shows after it: who has the left window, its size (0 to 2), Nina, what is on top in the
middle. An event that the model refuses is written too, when the product knows it: it has to refuse it as well.

Where the product is not the model, the event is changed here or left out, and nothing else is:
 1. A card that is closed, or that leaves the middle, leaves Home there, not the card under it.
 2. The person's touch of Home holds the left window beside it as a card does, until they are quiet (20.11a),
    and is a turn to Home as its button is.
 3. The tab of a radio that is folded away for a full view brings it back beside that view. The model refuses it: left out.
 4. While the car moves a film cannot be opened, and one that lies in the middle stays there and says why. Left out.
 5. With Nina pushed small, her sign opens her; the model refuses it. And made small by the person while a view that wants the
    whole screen is held or away, she leaves that view one step less: in the model its next step smaller shows nothing. So no
    step of hers while any view wants the whole screen.
 6. Nothing says yet that a turn cannot wait. Left out."""
import random
import sys

sys.path.insert(0, sys.argv[1])
import layout_model as m

scenes, steps, seed = (int(a) for a in (sys.argv[2:] + ["300", "60", "20"][len(sys.argv) - 2:]))
chance = random.Random(seed)
casts = [["nav", "radio", "film", "climate", "weather"], ["nav", "auto", "radio", "climate"], ["film", "radio", "notes", "climate"], ["radio", "climate", "weather"], ["nav", "film", "notes", "weather"]]

plain = m.phi
def phi(s):
    f = plain(s)
    h = f["holder"]
    if h and s.get("at_home") and s["busy"] and f["top"] == "home" and f["left"] > 1:  # 2
        f = dict(f, left=1, nina=s["wn"])
    return f
m.phi = phi

def product(s, ev):
    """The state after the event in the product, None if it is refused, or False if it is left out."""
    kind, who = ev
    f = phi(s)
    if kind == "urgent": return False  # 6
    if kind in ("open", "raise"):
        if (kind == "raise") != (who in s["views"]): return False
        if who == "film" and not s["parked"]: return False  # 4
        if who == f["top"] or (who == f["holder"] and s["notnow"] != who): return False  # up already; 3
    if kind == "close" and who not in (f["holder"], f["top"], "climate", "weather"): return False  # it has no cross on the screen
    if kind == "close" and who not in s["views"]: return False
    if kind == "car" and not who and "film" in s["views"] and f["holder"] != "film" and "film" not in s["yielded"]: return False  # 4
    if kind == "nina" and any(w == 3 for _, _, w in s["views"].values()): return False  # 5
    if kind == "touch":
        if f["left"] >= 2: return False  # the middle is not there
        n = dict(s, busy=True, at_home=f["top"] == "home")
        if n["at_home"]: n["home_a"] = n["clock"]; n["clock"] += 1
        return n
    if kind == "home" and f["left"] >= 2: return False
    if ev == ("left", 1) and s.get("at_home") and s["busy"] and f["top"] == "home" and f["left"] == 1 and not s["call"] and s["views"][f["holder"]][2] > 1:  # 2
        c, a, w = s["views"][f["holder"]]
        return dict(s, busy=False, at_home=False, views=dict(s["views"], **{f["holder"]: (c, a, 2)}))
    n = m.step(s, ev)
    if n is None: return None
    n["at_home"] = s.get("at_home", False)
    if not n["busy"]: n["at_home"] = False
    if kind == "home": n["at_home"] = True
    if kind == "close" and f["top"] == "home" and who != f["holder"]:  # a touch of Home
        n["at_home"] = True; n["home_a"] = n["clock"]; n["clock"] += 1
    if kind in ("open", "raise"): n["at_home"] = False
    g = phi(n)
    top = f["top"]
    if top != "home" and (top not in n["views"] or top == g["holder"]) and kind not in ("open", "raise"):  # 1
        n["home_a"] = n["clock"]; n["clock"] += 1
        if kind == "close" and who == top: n["busy"] = False; n["at_home"] = False
    return n

evs = m.events()
print("# Made by experience/layout_scenes.py from ivx-docs design/IVX-HMI/layout-model: not to be changed by hand.")
for _ in range(scenes):
    cast = chance.choice(casts)
    s = m.init()
    print("scene")
    done = 0
    while done < steps:
        kind, who = ev = chance.choice(evs)
        if kind in ("open", "raise", "close") and who not in cast: continue
        if kind == "close" and chance.random() < .5: continue
        n = product(s, ev)
        if n is False or (n is None and chance.random() < .8): continue
        if n is not None: s = n
        f = phi(s)
        print(kind, {None: "-", True: "yes", False: "no"}.get(who, who) if not isinstance(who, int) or isinstance(who, bool) else who, f["holder"] or "-", min(f["left"], 2), f["nina"], f["top"])
        done += 1
