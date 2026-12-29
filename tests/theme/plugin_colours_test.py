#!/usr/bin/env python3
"""No colour written in a plugin (ivx-docs IVX_Invariants INV-3, IVX-HMI-DAY): //tests/theme:plugin_colours_test.

    python3 tests/theme/plugin_colours_test.py          the tree's plugins/*/, as the test is given them

A plugin's views take their colours from the Theme's roles (QML) or ivx.js's variables (its pages), so that day and night both
work. In every QML, JS, CSS and HTML file under plugins/*/ the test finds a colour written out: "#rgb", "#rrggbb", "#aarrggbb",
rgb()/rgba()/hsl()/hsla() and the like, Qt.rgba/hsla/hsva of numbers, Qt.tint/darker/lighter/color of a string, and a named
colour as a value ("white", "black", "red"...). "transparent" is no colour, and a role's read is none.

An exception is a line of plugin_colours.allow: the file, how many lines of it have a colour, and why. The count is exact: a file
that has more fails, and one that has fewer fails too until its number is lowered (or its line goes). Every line is a candidate
to remove, not a permission.

Every plugin module of MODULE.bazel (a path plugins/NAME) is in the test's list (PLUGINS of tests/theme/BUILD.bazel): a plugin
added without its view_files is not left unchecked.
"""
import argparse
import pathlib
import re
import sys
import unittest

HERE = pathlib.Path(__file__).resolve().parent
NAMED = r"white|black|red|green|blue|gray|grey|yellow|orange|purple|pink|cyan|magenta|brown|silver|gold|navy|teal|lime|maroon"
FUNCS = r"rgba?|hsla?|hwb|lab|lch|oklab|oklch"
QML = re.compile(rf"[\"'](#[0-9a-fA-F]{{3,8}}|{NAMED})[\"']|[\"']\s*({FUNCS})\(|"
                 rf"\bQt\.(rgba|hsla|hsva)\s*\(\s*[\d.]|\bQt\.(tint|darker|lighter|color)\s*\(\s*[\"']", re.I)
WEB = re.compile(rf"#[0-9a-fA-F]{{3,8}}\b(?![\w-])|\b({FUNCS})\(|:\s*({NAMED})\b(?!-)|[\"']({NAMED})[\"']", re.I)
SUFFIXES = (".qml", ".js", ".mjs", ".css", ".html")


def code_of(path, text):
    """The text without its comments, line for line (a comment's lines stay, empty)."""
    keep = lambda m: "\n" * m.group().count("\n")
    if path.endswith(".html"):
        return re.sub(r"<!--.*?-->", keep, text, flags=re.S)
    text = re.sub(r"/\*.*?\*/", keep, text, flags=re.S)
    return re.sub(r"(?<![:\"'])//.*", "", text)    # not a URL's //


def found(path, text):
    """The lines of a file with a colour written out: (number, line)."""
    rx = QML if path.endswith(".qml") else WEB
    lines, code = text.splitlines(), code_of(path, text).splitlines()
    return [(n, lines[n - 1].strip()) for n, c in enumerate(code, 1) if rx.search(c)]


def repo_path(given):
    """plugins/NAME/... of a file as Bazel gives it (../NAME+/x of a plugin module, plugins/x of the main one)."""
    s = str(given).replace("\\", "/")
    m = re.search(r"(?:^|/)([A-Za-z0-9_]+)\+/(.*)$", s)
    if m:
        return f"plugins/{m.group(1)}/{m.group(2)}"
    i = s.find("plugins/")
    return s[i:] if i >= 0 else s


def read_allow(text):
    """plugin_colours.allow: {path: (count, why, line number)}; faults of its own lines."""
    allow, faults = {}, []
    for n, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split(None, 2)
        if len(parts) < 3 or not parts[1].isdigit() or len(parts[2].split()) < 3:
            faults.append(f"plugin_colours.allow:{n}: wants PATH COUNT WHY (a reason of some words): {line}")
            continue
        if parts[0] in allow:
            faults.append(f"plugin_colours.allow:{n}: {parts[0]} twice")
        allow[parts[0]] = (int(parts[1]), parts[2], n)
    return allow, faults


def judge(files, allow):
    """What is wrong: colours not allowed, counts that differ, lines of files without colours or not there."""
    faults, seen = [], set()
    for path, text in sorted(files.items()):
        hits = found(path, text)
        if path in allow:
            seen.add(path)
            want = allow[path][0]
            if len(hits) > want:
                faults.append(f"{path}: {len(hits)} lines with a colour, {want} allowed (plugin_colours.allow:{allow[path][2]}); "
                              f"take a Theme role. First: {hits[0][0]}: {hits[0][1][:100]}")
            elif len(hits) < want:
                faults.append(f"{path}: {len(hits)} lines with a colour now, {want} allowed: lower its number in "
                              f"plugin_colours.allow:{allow[path][2]}" + (" (or take its line away)" if not hits else ""))
        else:
            for n, line in hits:
                faults.append(f"{path}:{n}: a colour written out, take a Theme role (IVX-HMI-DAY): {line[:110]}")
    for path, (_, _, n) in allow.items():
        if path not in seen:
            faults.append(f"plugin_colours.allow:{n}: {path} is not a plugin's file the test is given: take its line away")
    return faults


def modules(text):
    """The plugin modules of MODULE.bazel: those overridden with a path plugins/NAME."""
    return set(re.findall(r'local_path_override\(\s*module_name\s*=\s*"[^"]+",\s*path\s*=\s*"plugins/([^"/]+)"', text))


def given():
    """files {repo path: text}, plugins listed, plugins whose plugin.yaml came, MODULE.bazel's text, the allow list's text."""
    ap = argparse.ArgumentParser()
    ap.add_argument("--plugins", default="")
    ap.add_argument("--module")
    ap.add_argument("--allow", default=str(HERE / "plugin_colours.allow"))
    ap.add_argument("files", nargs="*")
    a = ap.parse_args()
    root = HERE.parents[1]
    if a.files:
        paths = [pathlib.Path(f) for f in " ".join(a.files).split()]    # an empty filegroup gives ""
        listed = set(filter(None, a.plugins.split(",")))
        module = pathlib.Path(a.module).read_text()
    else:   # by hand, in the tree
        paths = [p for p in sorted((root / "plugins").glob("*/**/*")) if p.is_file() and "node_modules" not in p.parts]
        module = (root / "MODULE.bazel").read_text()
        listed = modules(module)
    rel = [repo_path(p if a.files else p.relative_to(root)) for p in paths]
    files = {r: p.read_text(errors="replace") for r, p in zip(rel, paths) if p.suffix in SUFFIXES}
    yamls = {r.split("/")[1] for r in rel if re.fullmatch(r"plugins/[^/]+/plugin\.yaml", r)}   # the plugins truly given
    return files, listed, yamls, module, pathlib.Path(a.allow).read_text()


class Judge(unittest.TestCase):
    """The rule itself, on files made here."""

    def test_finds(self):
        for path, line in [("a.qml", 'color: "#fff"'), ("a.qml", "color: 'white'"), ("a.qml", "color: Qt.rgba(1, 0, 0, .5)"),
                           ("a.qml", 'color: Qt.darker("#123456")'), ("a.qml", 'color: "rgba(0,0,0,.4)"'),
                           ("a.js", "el.style.color = '#80ffffff'"), ("a.js", "{color: 'red'}"), ("a.css", "a { color: black; }"),
                           ("a.css", "a { background: hsl(10 50% 50%); }"), ("a.html", '<td bgcolor="white">'),
                           ("a.html", '<div style="color:#abc">')]:
            self.assertTrue(found(path, line + "\n"), f"{path}: not found: {line}")

    def test_passes(self):
        for path, line in [("a.qml", 'color: "transparent"'), ("a.qml", "color: Theme.text"),
                           ("a.qml", "color: Qt.rgba(Theme.text.r, Theme.text.g, Theme.text.b, .5)"), ("a.qml", '// was "#fff"'),
                           ("a.js", "x.style.color = 'var(--ivx-text)'"), ("a.css", "a { color: var(--fg); background: transparent; }"),
                           ("a.css", "/* white */ a { border-color: currentColor; }"), ("a.js", "fetch('https://x.test/#a')"),
                           ("a.html", "<!-- #fff --><p>red sky</p>"), ("a.css", "a { white-space: nowrap; }")]:
            self.assertFalse(found(path, line + "\n"), f"{path}: taken for a colour: {line}")

    def test_multiline_comment(self):
        self.assertEqual(found("a.js", "/*\n color: '#fff'\n*/\nx = '#000'\n"), [(4, "x = '#000'")])

    def test_allow_is_exact(self):
        allow, faults = read_allow("plugins/x/a.js 1 a reason of words\n")
        self.assertFalse(faults)
        self.assertFalse(judge({"plugins/x/a.js": "c = '#fff'\n"}, allow))
        self.assertTrue(judge({"plugins/x/a.js": "c = '#fff'\nd = '#000'\n"}, allow))          # more
        self.assertTrue(judge({"plugins/x/a.js": "c = 1\n"}, allow))                           # fewer: lower it
        self.assertTrue(judge({}, allow))                                                       # gone: take it away
        self.assertTrue(read_allow("plugins/x/a.js 1\n")[1])                                    # no reason
        self.assertTrue(read_allow("plugins/x/a.js some reason here\n")[1])                     # no count

    def test_paths(self):
        self.assertEqual(repo_path("../agenda+/web/live/nina-ui.js"), "plugins/agenda/web/live/nina-ui.js")
        self.assertEqual(repo_path("external/web_radio+/qml/Card.qml"), "plugins/web_radio/qml/Card.qml")
        self.assertEqual(repo_path("plugins/template-web/page.js"), "plugins/template-web/page.js")


class Plugins(unittest.TestCase):
    """The plugins of the tree."""

    @classmethod
    def setUpClass(cls):
        cls.files, cls.listed, cls.yamls, cls.module, allow = given()
        cls.allow, cls.allow_faults = read_allow(allow)

    def test_every_plugin_is_given(self):
        want = modules(self.module)
        self.assertGreaterEqual(len(want), 11)
        self.assertEqual(sorted(want - self.listed), [], "plugin modules not in PLUGINS of tests/theme/BUILD.bazel")
        self.assertEqual(sorted(want - self.yamls), [], "plugins whose view_files did not come (their plugin.yaml is in it)")
        self.assertGreaterEqual(len(self.files), 73)
        self.assertGreaterEqual(sum(p.endswith(".qml") for p in self.files), 12)

    def test_allow_list(self):
        self.assertEqual(self.allow_faults, [])

    def test_no_colour_written(self):
        faults = judge(self.files, self.allow)
        self.assertEqual(faults, [], "\n" + "\n".join(faults))


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
