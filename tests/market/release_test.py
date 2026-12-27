"""market/release.py listing: schema 2 as it was; schema 3 with each package's address and the hosts it may be sent on to.

mender-artifact, rpm and PyYAML stand aside: what an artifact says of itself is this test's, and only the listing is looked at.
"""
import importlib.util
import json
import os
import pathlib
import sys
import types
import unittest

RELEASE = pathlib.Path(__file__).resolve().parents[2] / "market/release.py"
TMP = pathlib.Path(os.environ.get("TEST_TMPDIR", "/tmp")) / "release"
GITHUB = "https://github.com/example/radio/releases/download/v1.0.0"

sys.modules.setdefault("yaml", types.ModuleType("yaml"))
spec = importlib.util.spec_from_file_location("release", RELEASE)
release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release)


def artifact(name, version, machine="x86_64"):
    """A stand-in for a plugin's signed artifact: its bytes, and what it says of itself."""
    file = TMP / f"ivx-plugin-{name}-{version}.{machine}.mender"
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_bytes(f"{name} {version} {machine}".encode())
    said[file.name] = ({"name": name, "version": version}, {"machine": machine, "qt": "6.12.0", "interface": "0123456789abcdef"})
    return file


said = {}


def dump(*what, **more):
    """mender-artifact dump --files F --meta-data M FILE: an rpm whose manifest is the file's, and its meta data."""
    words = [str(w) for w in what]
    file, files, meta = pathlib.Path(words[-1]), pathlib.Path(words[words.index("--files") + 1]), pathlib.Path(words[words.index("--meta-data") + 1])
    files.mkdir(parents=True)
    meta.mkdir(parents=True)
    (files / f"{file.name}.rpm").write_text(file.name)
    (meta / "0000").write_text(json.dumps(said[file.name][1]))
    return b""


release.run = dump
release.manifest = lambda rpms: said[rpms[0].read_text()][0]
release.write = lambda out, name, kind, files, meta=None: None


def listing(*args):
    out = TMP / "out"
    sys.argv = ["release.py", "listing", "-o", str(out), *map(str, args)]
    release.main()
    return json.loads((out / "marketplace.json").read_text())


def packages(made):
    return [p for e in made["plugins"] for v in e["versions"] for p in v["packages"]]


class Listing(unittest.TestCase):
    def refused(self, *args):
        with self.assertRaises(SystemExit) as no:
            listing(*args)
        return str(no.exception.code)

    def test_schema_2_as_it_was(self):
        made = listing("--number", 1, artifact("radio", "1.0.0"))
        self.assertEqual(made["schema"], 2)
        self.assertNotIn("hosts", made)
        self.assertEqual(sorted(packages(made)[0]), ["file", "machine", "sha256", "size"])

    def test_schema_3_by_a_base(self):
        made = listing("--number", 1, "--url-base", GITHUB + "/", "--host", "objects.githubusercontent.com", artifact("radio", "1.0.0"), artifact("radio", "1.0.0", "aarch64"))
        self.assertEqual((made["schema"], made["hosts"]), (3, ["objects.githubusercontent.com"]))
        self.assertEqual({p["url"] for p in packages(made)}, {f"{GITHUB}/ivx-plugin-radio-1.0.0.x86_64.mender", f"{GITHUB}/ivx-plugin-radio-1.0.0.aarch64.mender"})
        self.assertEqual({p["file"] for p in packages(made)}, {"ivx-plugin-radio-1.0.0.x86_64.mender", "ivx-plugin-radio-1.0.0.aarch64.mender"})

    def test_schema_3_by_file(self):
        one = artifact("radio", "1.0.0")
        made = listing("--number", 1, "--url", f"{one.name}={GITHUB}/{one.name}", one, artifact("chess", "1.0.0"))
        self.assertEqual(made["schema"], 3)
        self.assertEqual(made["hosts"], [])
        self.assertEqual({p["file"]: p.get("url") for p in packages(made)}, {one.name: f"{GITHUB}/{one.name}", "ivx-plugin-chess-1.0.0.x86_64.mender": None})

    def test_had_kept_and_schema_2_has_no_addresses(self):
        listing("--number", 1, "--url-base", GITHUB, "--host", "objects.githubusercontent.com", artifact("radio", "1.0.0"))
        had = TMP / "had.json"
        (TMP / "out/marketplace.json").rename(had)
        made = listing("--number", 2, "--had", had, "--host", "store.example", artifact("chess", "1.0.0"))
        self.assertEqual(made["hosts"], ["objects.githubusercontent.com", "store.example"])
        self.assertIn("url", next(p for p in packages(made) if "radio" in p["file"]))
        made = listing("--number", 2, "--had", had, "--schema", "2", artifact("chess", "1.0.0"))
        self.assertEqual(made["schema"], 2)
        self.assertNotIn("hosts", made)
        self.assertFalse(any("url" in p for p in packages(made)))

    def test_refused(self):
        one = artifact("radio", "1.0.0")
        self.assertIn("no https:// address", self.refused("--number", 1, "--url-base", "http://github.com/x", one))
        self.assertIn("no https:// address", self.refused("--number", 1, "--url", f"{one.name}=https://a@github.com/x", one))
        self.assertIn("no such file", self.refused("--number", 1, "--url", f"other.mender={GITHUB}/other.mender", one))
        self.assertIn("FILE=URL", self.refused("--number", 1, "--url", one.name, one))
        self.assertIn("not a host's name", self.refused("--number", 1, "--host", "objects.githubusercontent.com/x", one))
        self.assertIn("--schema 3", self.refused("--number", 1, "--schema", "2", "--host", "objects.githubusercontent.com", one))


if __name__ == "__main__":
    unittest.main()
