#!/usr/bin/env python3
"""One plugin of a repository of its own in the car's palettes (plugin_look.bzl): the rules that plugin_colours_test and theme_test
hold this tree's plugins to.

    plugin_look_test.py --plugin NAME --allow FILE VIEW_FILES...

- No colour written in its views (QML, JS, CSS, HTML; INV-3) but those of its own allow file, in plugin_colours.allow's form,
  its files named plugins/NAME/... as in this tree.
- Its own pages write no colour, and its live-look.js is the one every plugin has (pages.py).
"""
import argparse
import pathlib
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import pages  # noqa: E402
from plugin_colours_test import SUFFIXES, judge, read_allow  # noqa: E402


def given():
    ap = argparse.ArgumentParser()
    ap.add_argument("--plugin", required=True)
    ap.add_argument("--allow", required=True)
    ap.add_argument("files", nargs="+")
    a = ap.parse_args()
    paths = [pathlib.Path(f) for f in " ".join(a.files).split()]
    return a.plugin, paths, pathlib.Path(a.allow).read_text()


class Look(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.plugin, cls.paths, allow = given()
        cls.allow, cls.allow_faults = read_allow(allow)
        cls.files = {f"plugins/{cls.plugin}/{p}": p.read_text(errors="replace") for p in cls.paths if p.suffix in SUFFIXES}

    def test_given(self):
        self.assertIn(f"plugins/{self.plugin}/plugin.yaml", {f"plugins/{self.plugin}/{p}" for p in self.paths}, "its view_files")
        self.assertTrue(self.files, "no view of it was given")

    def test_allow_list(self):
        self.assertEqual(self.allow_faults, [])

    def test_no_colour_written(self):
        faults = judge(self.files, self.allow)
        self.assertEqual(faults, [], "\n" + "\n".join(faults))

    def test_own_pages(self):
        faults = pages.colours(pages.own(self.paths))
        self.assertEqual(faults, [], "\n" + "\n".join(faults))

    def test_live_look(self):
        copies = [p for p in self.paths if p.name == "live-look.js"]
        faults = pages.looks(copies) if copies else []
        self.assertEqual(faults, [], "\n" + "\n".join(faults))


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
