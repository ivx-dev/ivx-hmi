"""Nina turns the screen to what she attends to (ivx-docs IVX-HMI-BAR §2, §3: "Nina opens what she attends to"): every
view a plugin's manifest declares, and every view of another's (view_of), is a word her screen tool takes and her prompt
names, so that she can open it directly, as its button does. Cabin's views (seats, doors, charging) are declared in
ivx-cabin-plugin, outside this repository: they are named here as that design gives them.

    args: her screen prompt.md, tools.yaml, then the manifests that declare views
"""
import os
import re
import sys
import unittest

PROMPT, TOOLS, *MANIFESTS = (os.path.abspath(a) for a in sys.argv[1:])
del sys.argv[1:]
ELSEWHERE = {"seats", "doors", "charging"}  # ivx-cabin-plugin's views (IVX-HMI-BAR §3)


def views(manifest):
    """the view ids a manifest declares: its view.views, and its view_of"""
    found, inside = set(), False
    for line in manifest.splitlines():
        if re.match(r"\s*views:\s*(#.*)?$", line):
            inside = True
            continue
        if inside:
            m = re.match(r"\s*-\s*\{\s*id:\s*([\w-]+)", line)
            if m:
                found.add(m.group(1))
                continue
            inside = False
        m = re.match(r"\s*view_of:\s*\{.*\bid:\s*([\w-]+)", line)
        if m:
            found.add(m.group(1))
    return found


def unnamed(words, prompt, tools):
    """of the view words, those that her prompt or her tool's app field does not name (in quotes in the prompt, and in
    the app field's list)"""
    app = re.search(r"^\s*app:\s*\{.*$", tools, re.M)
    app = app.group(0) if app else ""
    return sorted(w for w in words if f'"{w}"' not in prompt or not re.search(rf"\b{re.escape(w)}\b", app))


class ScreenViews(unittest.TestCase):
    def test_every_view_is_her_word(self):
        declared = set()
        for path in MANIFESTS:
            with open(path) as f:
                declared |= views(f.read())
        self.assertTrue({"calendar", "todo", "notes", "timers", "routines"} <= declared, declared)  # Agenda's three, Timers' and Routines'
        with open(PROMPT) as f:
            prompt = f.read()
        with open(TOOLS) as f:
            tools = f.read()
        self.assertEqual(unnamed(declared | ELSEWHERE, prompt, tools), [])

    def test_her_prompt_is_not_too_long(self):
        # nina-car core/carcore/port/pack.go, maxPrompt: with one byte more she refuses the whole plugin, and has no
        # screen at all. It had 2423 from 27 to 28 December 2026.
        self.assertLessEqual(os.path.getsize(PROMPT), 2048)

    def test_control_a_view_she_does_not_name_is_found(self):
        manifest = "view:\n  views:\n    - {id: radar, name: Radar}\n    - {id: calendar, name: Calendar}\n  icon: x\n"
        self.assertEqual(views(manifest), {"radar", "calendar"})
        self.assertEqual(views("view_of: {plugin: agenda, id: timers, name: Timers}\n"), {"timers"})
        prompt, tools = 'show "calendar"', "      app: {required: true, description: \"calendar or home\"}\n"
        self.assertEqual(unnamed({"radar", "calendar"}, prompt, tools), ["radar"])
        self.assertEqual(unnamed({"calendar"}, "show calendar", tools), ["calendar"])  # not as a word she gives
        self.assertEqual(unnamed({"calendar"}, prompt, "app: {}"), ["calendar"])


if __name__ == "__main__":
    unittest.main()
