#!/usr/bin/env python3
"""The colours a plugin writes itself: each is the same by day and by night, where the catalog's Look (ivi-core/catalog/Look.qml)
changes with the car. Of one plugin's folder, of this repository or of another; it needs nothing of ivx-hmi, so a plugin's own CI
can run it as it is. It says what it finds and why it is there; whether a view may keep its own colours (`look: own`) it does
not decide, and says it of each file, so the person who decides sees it. 0: none found, 1: some.

    python3 colours.py FOLDER [FOLDER...]      each a plugin's folder, the one with plugin.yaml
    python3 colours.py --sum FOLDER...         one line for each file

Read: QML, JavaScript, HTML and CSS under the folder. Not read: what is not shown in a car (tests, host, standin, tools, build
output), and drawings (.svg): a sign is the catalog's (lint.py). Not counted: "transparent", which is no colour, and comments.
"""
import pathlib
import re
import sys

NOT_SHOWN = {"tests", "test", "host", "standin", "tools", "node_modules", ".git"}
SHOWN = {".qml", ".js", ".mjs", ".html", ".css"}
NAMED = ("black|white|red|green|blue|yellow|cyan|magenta|gray|grey|orange|purple|pink|brown|navy|teal|olive|maroon|lime|silver|gold|"
         "darkgray|darkgrey|lightgray|lightgrey|dimgray|dimgrey|darkred|darkgreen|darkblue|lightblue|lightgreen|steelblue|crimson")
RULES = (
    (re.compile(r"[\"'`](#[0-9a-fA-F]{3,8})\b[\"'`]?"), "{}: a colour of its own"),
    (re.compile(r"\b(Qt\.(?:rgba|rgb|hsla|hsva|hsl|hsv))\s*\("), "{}(): a colour of its own"),
    (re.compile(r"(?:^|[\s{;,(])(?:\w*[cC]olou?r\w*|fill|stroke|background)\s*[:=]\s*[\"'`]((?:%s))[\"'`]" % NAMED, re.M), "\"{}\": a colour of its own"),
    (re.compile(r"\bproperty\s+color\s+\w+\s*:\s*[\"']((?:%s))[\"']" % NAMED), "\"{}\": a colour of its own"),
)
CSS = (
    (re.compile(r"(?<![\w-])(#[0-9a-fA-F]{3,8})\b"), "{}: a colour of its own"),
    (re.compile(r"\b((?:rgba?|hsla?)\s*)\("), "{}(): a colour of its own"),
    (re.compile(r"(?:^|[\s{;])(?:color|background(?:-color)?|fill|stroke|border(?:-\w+)?-color)\s*:\s*((?:%s))\b" % NAMED, re.M), "{}: a colour of its own"),
)


def bare(text, css):
    """The text without its comments, each line where it was."""
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m[0].count("\n"), text, flags=re.S)
    text = re.sub(r"<!--.*?-->", lambda m: "\n" * m[0].count("\n"), text, flags=re.S)
    return text if css else re.sub(r"(?<![:\"'])//.*", "", text)


def found(file):
    css = file.suffix == ".css"
    text = bare(file.read_text(errors="replace"), css)
    styles = [m.span(1) for m in re.finditer(r"<style[^>]*>(.*?)</style>", text, re.S)] if file.suffix == ".html" else []
    out = []
    for rule, words in CSS if css else RULES:
        out += [(text.count("\n", 0, m.start(1)) + 1, words.format(m[1].strip())) for m in rule.finditer(text)]
    for a, b in styles:        # a page's own style is CSS
        for rule, words in CSS:
            out += [(text.count("\n", 0, a + m.start(1)) + 1, words.format(m[1].strip())) for m in rule.finditer(text[a:b])]
    return sorted(set(out))


def files(folder):
    for f in sorted(folder.rglob("*")):
        parts = f.relative_to(folder).parts
        if f.is_file() and f.suffix in SHOWN and not any(p in NOT_SHOWN or p.startswith("bazel-") or p == "build" for p in parts[:-1]):
            yield f


def own(folder):
    """What plugin.yaml's view says of its look: "own", or ""."""
    yaml = folder / "plugin.yaml"
    m = re.search(r"^  look: *(\S+)", re.sub(r"\s#.*", "", yaml.read_text()), re.M) if yaml.exists() else None
    return m[1] if m else ""


def main(args):
    summed = args[:1] == ["--sum"]
    folders = [pathlib.Path(a).resolve() for a in args[summed:]]
    if not folders or any(not f.is_dir() for f in folders):
        print(__doc__.split("\n\n")[1])
        return 2
    bad = 0
    for folder in folders:
        look = own(folder)
        said = f" (its view: look: {look})" if look else ""
        for f in files(folder):
            name = f.relative_to(folder)
            them = found(f)
            bad += len(them)
            if summed and them:
                print(f"{folder.name}/{name}: {len(them)}{said}")
            elif them:
                for line, why in them:
                    print(f"{folder.name}/{name}:{line}: {why}{said}")
    print(f"{bad} colours of their own" if bad else "no colours of their own")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
