#!/usr/bin/env python3
"""Makes CarConditions.inc: which deed on which signal is refused in which state of the car.

    vehicle/link/conditions.py NARRATIVES [--check]

NARRATIVES is a checkout of nina-narratives. Of it are read ontology/fields/car-conditions.yaml, the one table of the conditions (her
rules read the same), and ontology/fields/car.yaml, which says of each signal what thing it moves. What this program does not understand
in them stops it: a condition that is left out in silence would be a door that opens. Needs PyYAML. --check: writes nothing, and fails
when the file here is another one.
"""
import hashlib
import itertools
import pathlib
import subprocess
import sys

import yaml

HERE = pathlib.Path(__file__).resolve().parent
OUT = HERE / "CarConditions.inc"
STATES = {"state_unknown": "Unknown", "parked": "Parked", "started": "Ready", "driving": "Driving"}
DEEDS = ("open", "shut")
SWITCH = {"INACTIVE", "CLOSE", "OPEN", "ONE_SHOT_CLOSE", "ONE_SHOT_OPEN", "TILT_UP", "TILT_DOWN"}   # what Conditions.h understands


def stop(why):
    sys.exit(f"conditions.py: {why}")


def conditions(table):
    """{(class, thing or None): {deed: {state}}}"""
    out = {}
    for row in table["rows"]:
        if extra := set(row) - {"deed", "class", "car", "gives", "why", "ruled", "of"}:
            stop(f"a row has {sorted(extra)}, which this program does not know: {row}")
        if row["gives"] != "refused":
            stop(f"a row gives '{row['gives']}': only who asks can say whether that holds, and this code does not know who asks")
        if row["deed"] not in DEEDS or not row["car"] or set(row["car"]) - set(STATES):
            stop(f"a deed or a state that this program does not know: {row['deed']}, {row['car']}")
        for thing in row.get("of") or [None]:
            out.setdefault((row["class"], thing), {}).setdefault(row["deed"], set()).update(row["car"])
    return out


def shape(thing, name, p):
    words = p.get("words")
    if words:
        if set(words) - SWITCH:
            stop(f"{thing}.{name}: words of a switch that this program does not know: {sorted(set(words) - SWITCH)}")
        return "Switch"
    if p["datatype"] == "boolean":
        yes = p.get("stands", {}).get(True)
        if yes not in ("opened", "closed"):
            stop(f"{thing}.{name}: a yes or no that does not say which of them is open")
        return "YesOpens" if yes == "opened" else "YesShuts"
    if name == "position":
        return "Place"
    stop(f"{thing}.{name}: a {p['datatype']} that this program does not know")


def rows(car, held):
    known, out, used = {e.get("class") for e in car["entities"].values()}, [], set()
    for (cls, of) in held:
        if cls not in known or (of and car["entities"].get(of, {}).get("class") != cls):
            stop(f"no thing of the car is a {cls}" + (f" named {of}" if of else ""))
    for thing, e in car["entities"].items():
        deeds = {}
        for key in ((e.get("class"), None), (e.get("class"), thing)):
            for deed, states in held.get(key, {}).items():
                deeds.setdefault(deed, set()).update(states)
                used.add(key)
        if not deeds:
            continue
        at = e.get("at")
        spots = [dict(zip(at, one)) for one in itertools.product(*at.values())] if isinstance(at, dict) else [{}]
        for name, p in e["properties"].items():
            if p["type"] != "actuator":
                continue    # nobody can ask for it. An actuator is held to the conditions also where the table says that nobody sets it
            for spot in spots:
                out.append((e["path"].format(**spot, leaf=p["leaf"].format(**spot)), shape(thing, name, p), [deeds.get(d, set()) for d in DEEDS]))
    if left := set(held) - used:
        stop(f"conditions that hold for no signal: {left}")
    return sorted(out)


def main():
    if len(sys.argv) not in (2, 3) or sys.argv[2:] not in ([], ["--check"]):
        sys.exit(__doc__)
    fields = pathlib.Path(sys.argv[1]) / "ontology/fields"
    texts = {name: (fields / name).read_bytes() for name in ("car-conditions.yaml", "car.yaml")}
    held = conditions(yaml.safe_load(texts["car-conditions.yaml"]))
    made = rows(yaml.safe_load(texts["car.yaml"]), held)
    bits = lambda states: " | ".join(f"in(Car::{STATES[s]})" for s in STATES if s in states) or "0"   # noqa: E731
    commit = subprocess.run(["git", "-C", sys.argv[1], "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    text = "// Made by conditions.py from nina-narratives; not to be edited. What it was made from:\n"
    head = f"// commit {commit}\n" + "".join(f"// sha256 {hashlib.sha256(t).hexdigest()} {name}\n" for name, t in texts.items())
    body = "".join(f'{{"{path}", Shape::{how}, {bits(o)}, {bits(s)}}},\n' for path, how, (o, s) in made)
    if "--check" in sys.argv:
        have = OUT.read_text()
        if have.split("\n", 5)[5] != body:
            stop(f"{OUT.name} is not what this nina-narratives gives: run vehicle/link/conditions.py")
        print(f"conditions: {len(made)} signals, as {commit[:7]} has them")
        return
    OUT.write_text(text + head + "// path; how a value says what it does; the states in which opening is refused, and shutting\n" + body)
    print(f"{OUT.name}: {len(made)} signals of {len(held)} classes, from {commit[:7]}")


main()
