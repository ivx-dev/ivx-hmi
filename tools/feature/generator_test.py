"""Check the real locked projection and gen-fc seeds on every feature build."""

import json
from pathlib import Path
import sys
import tempfile
import unittest

from generate import generate


CONTRACT, PACKAGE, RADIO_UI, *INPUTS = map(Path, sys.argv[1:])
TEMPLATES = Path(__file__).parent / "templates"
RADIO = dict(id="radio", provider="radio", field="frequency_hz", unit="Hz")


def contents(folder):
    return {p.relative_to(folder): p.read_bytes() for p in folder.rglob("*") if p.is_file()}


class GeneratorTest(unittest.TestCase):
    def test_repeatable(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "output"
            generate(RADIO, CONTRACT, TEMPLATES, out, INPUTS, json.loads(RADIO_UI.read_text()), True)
            self.assertEqual(contents(out), contents(PACKAGE))
            hooks = next(p for p in INPUTS if p.name == "scaffold") / "apps/NativeControls/impl"
            for name in ("Radio_state.hh", "Radio_handlers.cc"):
                self.assertEqual((out / "radio-service/impl" / name).read_bytes(),
                                 (hooks / name).read_bytes())
            with self.assertRaises(FileExistsError):
                generate(RADIO, CONTRACT, TEMPLATES, out, INPUTS)

    def test_ui_descriptor(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            generate(RADIO, CONTRACT, TEMPLATES, out, INPUTS, json.loads(RADIO_UI.read_text()), True)
            ui = json.loads((out / "manifest.json").read_text())["ui"]
            self.assertEqual(ui["name"], "Radio")
            self.assertEqual([p["id"] for p in ui["presentations"]], ["radio.full", "radio.card"])
            self.assertFalse(ui["mandatory"])

    def test_invalid_ui(self):
        ui = json.loads(RADIO_UI.read_text())
        for bad, card in ((dict(ui, name=""), True), (dict(ui, colour="red"), True), (ui, False),
                          (dict(ui, presentations=[{"id": "x", "kind": "window"}]), True),
                          (dict(ui, presentations=[{"id": "x", "kind": "full"}] * 2), True),
                          (dict(ui, icon="../x"), True)):
            with self.subTest(ui=bad, card=card), tempfile.TemporaryDirectory() as tmp:
                with self.assertRaises(ValueError):
                    generate(RADIO, CONTRACT, TEMPLATES, Path(tmp), INPUTS, bad, card)

    def test_new_identity(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            generate(dict(RADIO, id="receiver"), CONTRACT, TEMPLATES, out, INPUTS)
            manifest = json.loads((out / "manifest.json").read_text())
            self.assertEqual(manifest["app"], "receiver-app")
            self.assertEqual(manifest["requires"], ["Radio.Snapshot"])
            self.assertEqual(manifest["service"], "radio-service")
            self.assertTrue((out / "radio-service/impl/Radio_handlers.cc").is_file())
            self.assertFalse((out / "receiver-service").exists())
            self.assertEqual(manifest["backend"], "receiver-backend")
            for name in ("Projection.h", "Wire.h", "Stub.cpp"):
                self.assertTrue((out / "receiver-backend" / name).is_file())

    def test_invalid_inputs(self):
        for change in (dict(id="../evil"), dict(provider="unknown"), dict(provider="camera"),
                       dict(field="missing"), dict(field="target"), dict(unit='"'),
                       dict(permission="admin")):
            with self.subTest(change=change), tempfile.TemporaryDirectory() as tmp:
                with self.assertRaises(ValueError):
                    generate(dict(RADIO, **change), CONTRACT, TEMPLATES, Path(tmp), INPUTS)
                self.assertFalse(contents(Path(tmp)))


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
