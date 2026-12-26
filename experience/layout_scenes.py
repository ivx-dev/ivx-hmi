#!/usr/bin/env python3
"""Scenes of chance out of the layout's reference model (ivx-docs, design/IVX-HMI/layout-model, HMI 20.11e), for layout_test:
    experience/layout_scenes.py MODEL_FOLDER [SCENES [STEPS [SEED]]] > experience/layout.scenes
A line is an event and what the model shows after it: who has the left window, its size (0 to 2), Nina, what is on top in the
middle. An event that the model refuses is written too, when the product knows it: it has to refuse it as well.

A view is closed where the screen has its cross, or by a word."""
import random
import sys

sys.path.insert(0, sys.argv[1])
import layout_model as m

scenes, steps, seed = (int(a) for a in (sys.argv[2:] + ["300", "60", "20"][len(sys.argv) - 2:]))
chance = random.Random(seed)
casts = [["nav", "radio", "film", "climate", "weather"], ["nav", "auto", "radio", "climate"], ["film", "radio", "notes", "climate"], ["radio", "climate", "weather"], ["nav", "film", "notes", "weather"]]

def product(s, ev):
    """The state after the event, None if it is refused, or False if nobody can do that."""
    kind, who = ev
    f = m.phi(s)
    if kind in ("open", "raise") and (kind == "raise") != (who in s["views"]): return False
    if kind == "close" and (who not in s["views"] or who not in (f["holder"], f["top"], "climate", "weather")): return False
    n = m.step(s, ev)
    if kind == "close" and who == f["holder"] and f["top"] == "home" and s["views"][who][1] == max([s["home_a"]] + [v[1] for v in s["views"].values()]):  # Home stays, no older card comes up
        n["home_a"] = n["clock"]; n["clock"] += 1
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
        f = m.phi(s)
        print(kind, {None: "-", True: "yes", False: "no"}.get(who, who) if not isinstance(who, int) or isinstance(who, bool) else who, f["holder"] or "-", min(f["left"], 2), f["nina"], f["top"])
        done += 1
