#!/usr/bin/env python3
"""A plugin's panels are made of the catalog's elements and have no look of their own
(ivi-core/catalog/README.md), and its `view.icon` is a sign that is drawn: 0, or 1 and what is wrong. Run by scripts/ci host.

    python3 tests/catalog/lint.py [FILE.qml...]
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
# From before the catalog. This list only shrinks.
NOT_YET = set()
RULES = (
    (re.compile(r"^\s*import\s+(?!(?:QtQml|IVX\.Catalog)\s*$)(\S+)", re.M), "import {}: only IVX.Catalog and QtQml"),
    (re.compile(r"\b(Look|Symbol|Frame)\b"), "{} is the catalog's own"),
    (re.compile(r"^\s*(color|font(?:\.\w+)?|radius|opacity|border(?:\.\w+)?|scale|rotation)\s*:", re.M), "{}: the look is the catalog's"),
    (re.compile(r"[\"'](#[0-9a-fA-F]{3,8})[\"']"), "{}: a colour"),
    (re.compile(r"\b(createQmlObject|createComponent|XMLHttpRequest)\b"), "{}: a panel shows its state and calls its plugin, nothing else"),
)


def faults(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m[0].count("\n"), text, flags=re.S)
    text = re.sub(r"(?<!:)//.*", "", text)
    return [(text.count("\n", 0, m.start(1)) + 1, words.format(m[1])) for rule, words in RULES for m in rule.finditer(text)]


def signs():
    """What is wrong with the sign of each plugin that is installed: on its card, and in the top bar."""
    drawn = {
        "ivi-core/catalog/Symbol.qml": re.compile(r"^\s+(\w+): \[", re.M),
        "system-ui/qml/Icon.qml": re.compile(r'\bcase "(\w+)":'),
    }
    for file in sorted(ROOT.glob("plugins/*/plugin.yaml")):
        if file.parent.name == "template":
            continue
        name = file.relative_to(ROOT)
        if not re.search(r"^view:", file.read_text(), re.M):
            continue  # it has no card
        icon = re.search(r"^  icon: *(\S+)", file.read_text(), re.M)
        if not icon:
            yield f"{name}: no view.icon: a dot stands on its card"
            continue
        for where, sign in drawn.items():
            if icon[1] not in sign.findall((ROOT / where).read_text()):
                yield f"{name}: icon {icon[1]} is not drawn in {where}"


def main():
    named = [pathlib.Path(a).resolve() for a in sys.argv[1:]]
    files = named or sorted([*ROOT.glob("plugins/*/qml/*.qml"), *ROOT.glob("tests/plugins/*/qml/*.qml")])
    bad = 0
    for file in files:
        name = str(file.relative_to(ROOT)) if file.is_relative_to(ROOT) else str(file)
        found = faults(file.read_text())
        if name in NOT_YET and not named:
            if not found:
                print(f"{name}: made of the catalog now: take it out of NOT_YET in tests/catalog/lint.py")
                bad += 1
            continue
        for line, why in found:
            print(f"{name}:{line}: {why}")
        bad += len(found)
    for wrong in [] if named else signs():
        print(wrong)
        bad += 1
    if not files:
        print("no panels found")
    return 1 if bad or not files else 0


sys.exit(main())
