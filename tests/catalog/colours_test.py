#!/usr/bin/env python3
"""colours.py on a plugin made for it, and CONTROLS: each fault planted in a copy of it must turn the test red. By hand:

    python3 tests/catalog/colours_test.py
"""
import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
SCRIPT = (HERE / "colours.py").read_text()
PLUGIN = {
    "plugin.yaml": "name: sample\nview:\n  kind: full\n  look: own   # its own\n",
    "qml/Full.qml": """import QtQuick
import IVX.Catalog
Rectangle {
    color: pressed ? "#d97757" : "#2b211c"
    border.color: Qt.rgba(1, 1, 1, 0.2)
    property color line: "white"
    property color none: "transparent"
    property color fromLook: Look.palette.text
    // color: "#ffffff" is said in a comment
    /* and "#000000" in another
       over two lines */
    property url link: "https://example.org/a#top"
    Text { text: "#1 of 3"; color: Look.palette.text }
}
""",
    "qml/Guide.js": "const shade = n => `#8000${n}`\nexport const ink = {fill: 'black', stroke: \"#123\"}\n",
    "web/page.css": ":root { --ink: var(--look-text); }\n.a { color: #fafafa; background: rgba(0, 0, 0, .5); }\n/* .b { color: red } */\n.c { border-left-color: navy; }\n",
    "web/index.html": "<html><head><style>\n.x { color: #abcdef }\n</style></head><body><a href=\"#top\">#top</a></body></html>\n",
    "tests/tst_view.qml": "import QtQuick\nRectangle { color: \"#ff0000\" }\n",
    "host/Main.qml": "import QtQuick\nWindow { color: \"black\" }\n",
    "assets/sign.svg": "<svg><path fill=\"#ff0000\"/></svg>\n",
}
WANT = """sample/qml/Full.qml:4: #2b211c: a colour of its own (its view: look: own)
sample/qml/Full.qml:4: #d97757: a colour of its own (its view: look: own)
sample/qml/Full.qml:5: Qt.rgba(): a colour of its own (its view: look: own)
sample/qml/Full.qml:6: "white": a colour of its own (its view: look: own)
sample/qml/Guide.js:1: #8000: a colour of its own (its view: look: own)
sample/qml/Guide.js:2: "black": a colour of its own (its view: look: own)
sample/qml/Guide.js:2: #123: a colour of its own (its view: look: own)
sample/web/index.html:2: #abcdef: a colour of its own (its view: look: own)
sample/web/page.css:2: #fafafa: a colour of its own (its view: look: own)
sample/web/page.css:2: rgba(): a colour of its own (its view: look: own)
sample/web/page.css:4: navy: a colour of its own (its view: look: own)
11 colours of their own
"""
CONTROLS = [
    ('NOT_SHOWN = {"tests", "test", "host",', 'NOT_SHOWN = {"test",', "a test's or the host's view is read"),
    ('    text = re.sub(r"/\\*.*?\\*/"', '    text = text or re.sub(r"/\\*.*?\\*/"', "a block comment is read"),
    ('return text if css else re.sub(r"(?<![:\\"\'])//.*", "", text)', 'return text', "a line comment is read"),
    ('(re.compile(r"\\b(Qt\\.(?:rgba|rgb|hsla|hsva|hsl|hsv))\\s*\\("), "{}(): a colour of its own"),', "", "Qt.rgba is not seen"),
    ('NAMED = ("black|white|red', 'NAMED = ("transparent|black|white|red', "transparent counts"),
    ('    (re.compile(r"\\bproperty\\s+color', '    (re.compile(r"\\bproperty\\s+colour', "a colour property's name is not seen"),
    ('    for a, b in styles:', '    for a, b in styles[:0]:', "a page's own style is not read"),
    ('said = f" (its view: look: {look})" if look else ""', 'said = ""', "look: own is not said"),
    ('    return 1 if bad else 0', '    return 0', "what it finds does not fail"),
    ('SHOWN = {".qml", ".js", ".mjs", ".html", ".css"}', 'SHOWN = {".qml", ".js", ".mjs", ".html", ".css", ".svg"}', "a drawing is read"),
]


def run(script):
    """(exit code, what it said) of the script on the sample, and on a plugin with none"""
    with tempfile.TemporaryDirectory() as t:
        at = pathlib.Path(t)
        (at / "colours.py").write_text(script)
        for name, text in PLUGIN.items():
            (at / "sample" / name).parent.mkdir(parents=True, exist_ok=True)
            (at / "sample" / name).write_text(text)
        (at / "clean/qml").mkdir(parents=True)
        (at / "clean/plugin.yaml").write_text("name: clean\n")
        (at / "clean/qml/Full.qml").write_text("import IVX.Catalog\nContent { Label { text: \"#1\" } }\n")
        one = subprocess.run([sys.executable, "-I", str(at / "colours.py"), str(at / "sample")], capture_output=True, text=True, timeout=60)
        none = subprocess.run([sys.executable, "-I", str(at / "colours.py"), str(at / "clean")], capture_output=True, text=True, timeout=60)
        return one.returncode, one.stdout, none.returncode, none.stdout


def good(result):
    code, said, clean, clean_said = result
    return code == 1 and said == WANT and clean == 0 and clean_said == "no colours of their own\n"


def main():
    result = run(SCRIPT)
    bad = not good(result)
    print("FAIL" if bad else "PASS", "colours.py finds each colour a plugin writes itself, and nothing else")
    if bad:
        print(result[1], result[3], sep="\n")
    for a, b, why in CONTROLS:
        assert SCRIPT.count(a) == 1, f"{SCRIPT.count(a)} times in colours.py: {a}"
        seen = not good(run(SCRIPT.replace(a, b)))
        bad += not seen
        print("seen" if seen else "NOT SEEN", "when", why)
    print("ALL GOOD" if not bad else f"{bad} WRONG")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
