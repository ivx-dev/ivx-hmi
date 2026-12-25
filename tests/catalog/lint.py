#!/usr/bin/env python3
"""A plugin's panels are made of the catalog's elements and have no look of their own
(ivi-core/catalog/README.md), and its `view.icon` is a sign that is drawn: 0, or 1 and what is wrong. Run by scripts/ci host.

    python3 tests/catalog/lint.py [FILE.qml...]
    python3 tests/catalog/lint.py --plugin FOLDER      one plugin, of another repository too

An expanded view has two faces, Simple.qml and Full.qml (ivi-core/README.md). `look: own` in a view leaves out the rules of the look.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
# From before the catalog. This list only shrinks.
NOT_YET = set()
# From before the two faces. This list only shrinks.
ONE_FACE_YET = {"agenda", "feeds", "hvac", "narration", "timers", "videos", "weather", "web_radio"}
RULES = (
    (re.compile(r"^\s*import\s+(?!(?:QtQml|IVX\.Catalog)\s*$)(\S+)", re.M), "import {}: only IVX.Catalog and QtQml"),
    (re.compile(r"\b(Look|Symbol|Frame)\b"), "{} is the catalog's own"),
    (re.compile(r"^\s*(color|font(?:\.\w+)?|radius|opacity|border(?:\.\w+)?|scale|rotation)\s*:", re.M), "{}: the look is the catalog's"),
    (re.compile(r"[\"'](#[0-9a-fA-F]{3,8})[\"']"), "{}: a colour"),
    (re.compile(r"\b(createQmlObject|createComponent|XMLHttpRequest)\b"), "{}: a panel shows its state and calls its plugin, nothing else"),
    (re.compile(r"\b(width *[<>]=? *\d+|\d+ *[<>]=? *\w*\.?width)\b"), "{}: which face stands is model.room's to say"),
)
OF_THE_LOOK = RULES[:-2]


def view(folder, key):
    """A line of the view in plugin.yaml: its value, or None."""
    text = re.sub(r"\s#.*", "", (folder / "plugin.yaml").read_text()) if (folder / "plugin.yaml").exists() else ""
    found = re.search(rf"^  {key}: *(.+)$", text, re.M)
    return found and found[1].strip()


def faces(folder):
    """What is wrong with the faces of a plugin's expanded view."""
    shown = re.sub(r"\s#.*", "", (folder / "plugin.yaml").read_text())
    if not re.search(r"kind: (full|pane)\b", shown):
        return
    qml = {name: (folder / "qml" / name).exists() for name in ("Simple.qml", "Full.qml", "Panel.qml", "Pane.qml")}
    pages = "".join(f.read_text() for f in sorted(folder.glob("web/*")) if f.suffix in (".html", ".js"))
    for file in sorted(folder.glob("qml/*.qml")):  # Content is what a view's root is, and nothing within one
        if file.name not in (*qml, "Card.qml") and re.search(r"^Content \{", file.read_text(), re.M):
            yield f"{file.name}: one face too many: over the whole width it is Full.qml, wider"
    if qml["Simple.qml"] != qml["Full.qml"]:
        yield "of Simple.qml and Full.qml one is not there"
    elif qml["Simple.qml"] and (qml["Panel.qml"] or qml["Pane.qml"]):
        yield "Panel.qml or Pane.qml beside the two faces: nobody shows it"
    elif not qml["Simple.qml"] and "ivx.room" not in pages and not view(folder, "one_face"):
        yield "one face for every size: Simple.qml and Full.qml, a page that reads ivx.room, or `one_face: WHY`"


def faults(text, own=False):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m[0].count("\n"), text, flags=re.S)
    text = re.sub(r"(?<!:)//.*", "", text)
    return [(text.count("\n", 0, m.start(1)) + 1, words.format(m[1])) for rule, words in RULES if not (own and (rule, words) in OF_THE_LOOK) for m in rule.finditer(text)]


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
    plugin = pathlib.Path(sys.argv[2]).resolve() if sys.argv[1:2] == ["--plugin"] and len(sys.argv) == 3 else None
    named = sorted(plugin.glob("qml/*.qml")) if plugin else [pathlib.Path(a).resolve() for a in sys.argv[1:]]
    files = named or sorted([*ROOT.glob("plugins/*/qml/*.qml"), *ROOT.glob("tests/plugins/*/qml/*.qml")])
    bad = 0
    for file in files:
        name = str(file.relative_to(ROOT)) if file.is_relative_to(ROOT) else str(file)
        found = faults(file.read_text(), view(file.parent.parent, "look") == "own")
        if name in NOT_YET and not named:
            if not found:
                print(f"{name}: made of the catalog now: take it out of NOT_YET in tests/catalog/lint.py")
                bad += 1
            continue
        for line, why in found:
            print(f"{name}:{line}: {why}")
        bad += len(found)
    for folder in [plugin] if plugin else [] if named else sorted(f.parent for f in [*ROOT.glob("plugins/*/plugin.yaml"), *ROOT.glob("tests/plugins/*/plugin.yaml")]):
        wrong = list(faces(folder))
        if not plugin and folder.name in ONE_FACE_YET:
            if not wrong:
                print(f"{folder.name}: has two faces now: take it out of ONE_FACE_YET in tests/catalog/lint.py")
                bad += 1
            continue
        for why in wrong:
            print(f"{folder.name}: {why}")
        bad += len(wrong)
    for wrong in [] if named or plugin else signs():
        print(wrong)
        bad += 1
    if not files and not plugin:
        print("no panels found")
    return 1 if bad or not (files or plugin) else 0


sys.exit(main())
