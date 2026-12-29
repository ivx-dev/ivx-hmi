#!/usr/bin/env python3
"""Day and night (ivx-docs IVX-HMI-DAY v0.1 §3, §6), what can be read in the files: //tests/theme:theme_test.

    python3 tests/theme/theme_test.py FILE...       the System UI's QML, the catalog's, ivx.js, our own pages' files

- Every role is in both of the System UI's palettes (Theme.qml `night` and `day`) and is the Theme's; so in the catalog's Look.qml.
- No colour is written in the System UI's QML but in Theme.qml: no "#…", no named colour, no Qt.rgba/hsla/hsva/tint/darker/lighter.
  Nor in our own pages (plugins/*/web, the template's), which have the variables of ivx.js; Live's files (web/live/) are hers.
- The contrast of each text role on its ground, by WCAG 2's formula, meets §3: primary 5.6:1 at night and 12:1 by day, secondary
  4.5:1, words on the accent (and on the catalog's red and green) 4.27:1, a caution's words 4.27:1, a link 3:1 (it is underlined
  or otherwise marked: never colour alone).
- Theme.qml, Look.qml and ivx.js have Solarized's values, the same for the same role.
- live-look.js, Live's cards in the car's palettes, is the same in every plugin that has it, and as tests/theme/live-look.js
  (pages.py: a plugin of a repository of its own is held to the same, by plugin_look.bzl).
"""
import pathlib
import re
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import pages  # noqa: E402

SOLARIZED = {"base03": "#002b36", "base02": "#073642", "base01": "#586e75", "base00": "#657b83", "base0": "#839496", "base1": "#93a1a1",
             "base2": "#eee8d5", "base3": "#fdf6e3", "yellow": "#b58900", "orange": "#cb4b16", "red": "#dc322f", "magenta": "#d33682",
             "violet": "#6c71c4", "blue": "#268bd2", "cyan": "#2aa198", "green": "#859900"}
S = SOLARIZED
FILES = [pathlib.Path(a) for a in sys.argv[1:]] or [*pathlib.Path(__file__).resolve().parents[2].glob("system-ui/qml/*.qml")]
NAMED = r"white|black|transparent|red|green|blue|gray|grey|yellow|orange|purple|pink|cyan|magenta|brown|silver|gold|navy|teal|lime|maroon"
# A colour written out: a string, or Qt's functions of numbers or of a string. Qt.rgba of a role's own parts (an alpha of it) is a role.
QML_COLOUR = re.compile(rf"[\"'](#[0-9a-fA-F]{{3,8}}|{NAMED})[\"']|\bQt\.(rgba|hsla|hsva)\s*\(\s*[\d.]|\bQt\.(tint|darker|lighter)\s*\(\s*[\"']")
WEB_NAMED = NAMED.replace("transparent|", "")   # nothing is not a colour
WEB_COLOUR = re.compile(r"#[0-9a-fA-F]{3,8}\b(?![\w-])|\b(rgba?|hsla?|hwb|lab|lch|oklab|oklch)\(|"
                        rf":\s*({WEB_NAMED})\b(?!-)", re.I)


def one(name):
    found = [f for f in FILES if f.name == name]
    assert len(found) == 1, f"{name}: given {len(found)} times"
    return found[0].read_text()


def palette(text, name):
    """The colours of a palette, `readonly property QtObject NAME: QtObject { … }`, by role."""
    block = re.search(rf"property QtObject {name}: QtObject \{{(.*?)\n    \}}", text, re.S)
    assert block, f"no palette {name}"
    return {role: value.lower() for role, value in re.findall(r"property color (\w+): \"(#[0-9a-fA-F]{6,8})\"", block[1])}


def rgba(value):
    """#rrggbb or #aarrggbb (Qt's order) as r, g, b in 0..1 and alpha."""
    h = value.lstrip("#")
    a = int(h[:2], 16) / 255 if len(h) == 8 else 1
    h = h[2:] if len(h) == 8 else h
    return [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)], a


def over(top, under):
    (c, a), (u, _) = rgba(top), rgba(under)
    return "#" + "".join(f"{round((a * x + (1 - a) * y) * 255):02x}" for x, y in zip(c, u))


def luminance(value):
    c, _ = rgba(value)
    c = [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c]
    return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]


def contrast(a, b):
    x, y = sorted((luminance(a), luminance(b)), reverse=True)
    return (x + 0.05) / (y + 0.05)


class Theme(unittest.TestCase):
    def setUp(self):
        self.text = one("Theme.qml")
        self.night, self.day = palette(self.text, "night"), palette(self.text, "day")

    def test_roles_in_both(self):
        self.assertEqual(set(self.night), set(self.day))
        for role in ["background", "surface", "line", "text", "muted", "accent", "accentText", "link",
                     "yellow", "orange", "red", "magenta", "violet", "blue", "cyan", "green"]:
            self.assertIn(role, self.night)
        for role in self.night:  # each is the Theme's, of the palette of the mode
            self.assertRegex(self.text, rf"readonly property color {role}: pick\(day\.{role}, night\.{role}\)")

    def test_solarized(self):
        n, d = self.night, self.day
        self.assertEqual([n["background"], n["surface"], n["text"], n["muted"]], [S["base03"], S["base02"], S["base1"], S["base0"]])
        self.assertEqual([d["background"], d["surface"], d["text"], d["muted"]], [S["base3"], S["base2"], S["base02"], S["base01"]])
        for p in (n, d):
            self.assertEqual([p["accent"], p["accentText"], p["link"]], [S["orange"], S["base3"], S["blue"]])
            for accent in ["yellow", "orange", "red", "magenta", "violet", "blue", "cyan", "green"]:
                self.assertEqual(p[accent], S[accent])
        self.assertIn("Copyright (c) 2011 Ethan Schoonover", self.text)
        self.assertIn("Permission is hereby granted, free of charge", self.text)

    def test_contrast(self):
        for p, primary in ((self.night, 5.6), (self.day, 12.0)):
            self.assertGreaterEqual(round(contrast(p["text"], p["background"]), 2), primary)
            self.assertGreaterEqual(contrast(p["muted"], p["background"]), 4.5)
            self.assertGreaterEqual(contrast(p["text"], p["surface"]), 4.5)       # a tab's words on its fill
            self.assertGreaterEqual(round(contrast(p["accentText"], p["accent"]), 2), 4.27)
            self.assertGreaterEqual(contrast(p["text"], over(p["scrim"], p["background"])), 4.5)
            self.assertGreaterEqual(contrast(p["link"], p["background"]), 3)

    def test_no_colour_outside(self):
        qml = [f for f in FILES if f.suffix == ".qml" and f.parent.name == "qml" and f.name != "Theme.qml"]
        self.assertGreaterEqual(len(qml), 6)    # Arrows.qml went with 3ac475f
        for f in qml:
            for n, line in enumerate(f.read_text().splitlines(), 1):
                code = line.split("//")[0]
                self.assertIsNone(QML_COLOUR.search(code), f"{f.name}:{n}: a colour outside Theme.qml: {line.strip()}")


class Catalog(unittest.TestCase):
    def setUp(self):
        self.text = one("Look.qml")
        self.night, self.day = palette(self.text, "night"), palette(self.text, "day")

    def test_roles(self):
        self.assertEqual(set(self.night), set(self.day))
        for role in self.night:
            self.assertRegex(self.text, rf"readonly property color {role}: palette\.{role}\n")

    def test_same_as_theme(self):
        theme = one("Theme.qml")
        for name, look in (("night", self.night), ("day", self.day)):
            t = palette(theme, name)
            self.assertEqual([look["ground"], look["text"], look["second"], look["accent"], look["accentText"], look["cardLine"]],
                             [t["background"], t["text"], t["muted"], t["accent"], t["accentText"], t["line"]])

    def test_contrast(self):
        for p, primary in ((self.night, 5.6), (self.day, 12.0)):
            self.assertGreaterEqual(round(contrast(p["text"], p["ground"]), 2), primary)
            for second in ("second", "note"):
                self.assertGreaterEqual(contrast(p[second], p["ground"]), 4.5)
            for words, ground in (("accentText", "accent"), ("accentText", "play"), ("accentText", "trouble"), ("goodText", "good"),
                                  ("warn", "ground"), ("text", "quiet"), ("text", "field")):
                self.assertGreaterEqual(round(contrast(p[words], over(p[ground], p["ground"])), 2), 4.27, f"{words} on {ground}")
        # No veil over a picture (the owner, 28 December 2026): Look has none to give, and Frame.qml draws none.
        self.assertNotRegex(one("Look.qml"), r"veil|form(Top|Middle|Bottom)")
        self.assertNotRegex(one("Frame.qml"), r"Look\.(veil|form)|Q\.Gradient")

    def test_words_on_a_picture(self):
        """Light with a dark edge in both modes (the owner, 28 and 29 December 2026): roles that do not change with the mode, and they
        read on the edge even where the picture is white. Every element's words take their ink as `_ink`, or it would hold on a picture too."""
        words = one("Words.qml")
        for said in ("property color _light: Look.accentText", "color: _pictured ? _light : _ink", "style: _pictured ? Q.Text.Outline : Q.Text.Raised",
                     "styleColor: _pictured ? Look.night.shadow : Look.shadow"):
            self.assertIn(said, words)
        self.assertEqual(self.night["accentText"], self.day["accentText"])
        edge = over(self.night["shadow"], "#ffffff")
        self.assertGreaterEqual(contrast(self.night["accentText"], edge), 4.5)
        self.assertRegex(one("Frame.qml"), r"readonly property bool _pictured: drawn\.length > 0 && !bare")
        elements = [f for f in FILES if f.suffix == ".qml" and f.parent.name == "catalog"]
        self.assertGreaterEqual(len(elements), 30)
        for f in elements:
            for block in re.findall(r"^( *)(?:Words|Text|Note|Warn) \{(.*?)\n\1\}", "\n" + f.read_text(), re.M | re.S):
                self.assertNotRegex(re.sub(r"(Q\.)?Rectangle \{.*?\}", "", block[1], flags=re.S), r"(?m)^\s*color:", f"{f.name}: words with a `color`, not an `_ink`")

    def test_no_colour_in_elements(self):
        for f in (f for f in FILES if f.suffix == ".qml" and f.parent.name == "catalog" and f.name != "Look.qml"):
            for n, line in enumerate(f.read_text().splitlines(), 1):
                self.assertIsNone(QML_COLOUR.search(line.split("//")[0]), f"{f.name}:{n}: a colour outside Look.qml: {line.strip()}")


class Pages(unittest.TestCase):
    def test_ivx_js(self):
        text, theme = one("ivx.js"), one("Theme.qml")
        for mode in ("night", "day"):
            t = palette(theme, mode)
            line = re.search(rf"^\s+{mode}: \{{(.*?)\}},?$", text, re.M | re.S)[1]
            given = dict(re.findall(r"\"?([\w-]+)\"?: \"(#[0-9a-f]{6})\"", line))
            self.assertEqual([given["bg"], given["surface"], given["line"], given["text"], given["muted"], given["accent-text"]],
                             [t["background"], t["surface"], t["line"], t["text"], t["muted"], t["accentText"]])
        accents = dict(re.findall(r"(\w+): \"(#[0-9a-f]{6})\"", re.search(r"const Accents = \{(.*?)\}", text, re.S)[1]))
        self.assertEqual(accents.pop("accent"), S["orange"])
        self.assertEqual(accents.pop("link"), S["blue"])
        self.assertEqual(accents, {k: S[k] for k in accents} | {})
        self.assertEqual(set(accents), {"yellow", "orange", "red", "magenta", "violet", "blue", "cyan", "green"})
        self.assertIn("root.dataset.mode = this.mode", text)
        self.assertIn("color-scheme", text)

    def test_scheme_h(self):
        """model.scheme (ivi-core/Scheme.h, IVX-HMI-VIEW §5) is ivx.js's palettes by the same roles, accent-text as accentText."""
        text, js = one("Scheme.h"), one("ivx.js")
        accents = dict(re.findall(r"(\w+): \"(#[0-9a-f]{6})\"", re.search(r"const Accents = \{(.*?)\}", js, re.S)[1]))
        for mode in ("night", "day"):
            line = re.search(rf"^\s+{mode}: \{{(.*?)\}},?$", js, re.M | re.S)[1]
            want = {k.replace("accent-text", "accentText"): v for k, v in re.findall(r"\"?([\w-]+)\"?: \"(#[0-9a-f]{6})\"", line)} | accents
            given = {}
            for role, both in re.findall(r'\{"(\w+)", QColor\(([^)]*)\)\}', text):
                two = re.findall(r'"(#[0-9a-f]{6,8})"', both)
                given[role] = two[0] if len(two) == 1 else two[0 if mode == "day" else 1]
            for role, value in want.items():
                self.assertEqual(given.get(role), value, f"Scheme.h {mode} {role}")
            for role in ("shadow", "clear"):    # ivx.js's rgba(): the ground at .85 and at 0, as #aarrggbb
                self.assertEqual(given[role][3:], given["bg"][1:], f"Scheme.h {mode} {role}")
            self.assertEqual(set(given), set(want) | {"shadow", "clear"})

    def test_own_pages(self):
        own = pages.own(FILES)
        self.assertGreaterEqual(len(own), 14)
        faults = pages.colours(own)
        self.assertEqual(faults, [], "\n" + "\n".join(faults))

    def test_live_look_the_same(self):
        """And the same as tests/theme/live-look.js, which a plugin of a repository of its own is held to (pages.py)."""
        copies = [f for f in FILES if f.name == "live-look.js"]
        self.assertEqual(len(copies), 4)    # agenda, timers, web_radio, videos (and Weather's, in its own repository)
        faults = pages.looks(copies)
        self.assertEqual(faults, [], "\n" + "\n".join(faults))


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
