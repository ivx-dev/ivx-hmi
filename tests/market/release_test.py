"""market/release.py listing: schema 2 as it was; schema 3 with each package's address and the hosts it may be sent on to.
And a plugin's artifact: the same bytes from two runs, and packages whose file names mender-artifact would refuse.

mender-artifact, rpm and PyYAML stand aside: what an artifact says of itself is this test's, and only the listing is looked at.
"""
import base64
import gzip
import importlib.util
import io
import json
import os
import pathlib
import shutil
import sys
import tarfile
import types
import unittest

RELEASE = pathlib.Path(__file__).resolve().parents[2] / "market/release.py"
TMP = pathlib.Path(os.environ.get("TEST_TMPDIR", "/tmp")) / "release"
GITHUB = "https://github.com/example/radio/releases/download/v1.0.0"

sys.modules.setdefault("yaml", types.ModuleType("yaml"))
spec = importlib.util.spec_from_file_location("release", RELEASE)
release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release)


def artifact(name, version, machine="x86_64", system=None, **more):
    """A stand-in for a plugin's signed artifact: its bytes, and what it says of itself."""
    file = TMP / f"ivx-plugin-{name}-{version}.{machine}.mender"
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_bytes(f"{name} {version} {machine}".encode())
    said[file.name] = ({"name": name, "version": version, **({"system": system} if system else {}), **more},
                       {"machine": machine} if machine == "any" else {"machine": machine, "qt": "6.12.0", "interface": "0123456789abcdef"})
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

    def test_keys_younger_than_the_interface(self):
        made = listing("--number", 1, artifact("radio", "1.0.0", system={"services": [{"name": "mpd"}], "memory_mb": 64}),
                       artifact("phone", "1.0.0", system={"units": {}, "address_families": ["bluetooth"], "folders": []}))
        versions = {e["name"]: e["versions"][0] for e in made["plugins"]}
        self.assertNotIn("keys", versions["radio"])  # as old as the number: as it was
        self.assertEqual(versions["phone"]["keys"], ["system.address_families", "system.units"])
        had = TMP / "had.json"
        (TMP / "out/marketplace.json").rename(had)
        self.assertIn("is another", self.refused("--number", 2, "--had", had, artifact("phone", "1.0.0", "aarch64")))
        made = listing("--number", 2, "--had", had, artifact("phone", "1.0.0", "aarch64", system={"address_families": ["bluetooth"], "units": {}}))
        self.assertEqual(len(next(e for e in made["plugins"] if e["name"] == "phone")["versions"][0]["packages"]), 2)

    def test_a_person_is_one_package_for_every_car(self):
        elio = {"kind": "persona", "category": "persons", "description": "Elio stands in for Nina."}
        entry = listing("--number", 1, artifact("persona-elio", "1.0.0", "any", **elio))["plugins"][0]
        self.assertEqual((entry["category"], entry["description"]), ("persons", "Elio stands in for Nina."))
        version = entry["versions"][0]
        self.assertFalse({"interface", "qt"} & set(version))
        self.assertEqual([p["machine"] for p in version["packages"]], ["any"])
        had = TMP / "had.json"
        (TMP / "out/marketplace.json").rename(had)
        self.assertIn("is another", self.refused("--number", 2, "--had", had, artifact("persona-elio", "1.0.0", **elio)))

    def test_a_name_for_a_person_stands_in_the_listing(self):
        entries = {e["name"]: e for e in listing("--number", 1, artifact("android-auto", "1.0.0", view={"title": "Android Auto"}), artifact("chess", "1.0.0"))["plugins"]}
        self.assertEqual(entries["android-auto"]["title"], "Android Auto")
        self.assertNotIn("title", entries["chess"])

    def test_a_small_picture_stands_in_the_listing(self):
        def webp(width, more=b""):
            return b"RIFF....WEBPVP8X....\0\0\0\0" + (width - 1).to_bytes(3, "little") + (127).to_bytes(3, "little") + more
        had, inside = release.run, {}

        def run(*what, **more):
            if what[0] == "rpm":
                return "".join(f"{release.PLUGINS}radio/{name}\n" for name in inside)
            return inside["avatar.webp"] if what[0] == "cpio" else b"" if what[0] == "rpm2cpio" else dump(*what, **more)
        release.run = run
        try:
            inside["avatar.webp"] = webp(128)
            made = listing("--number", 1, artifact("radio", "1.0.0", avatar="avatar.webp"), artifact("chess", "1.0.0"))
            entries = {e["name"]: e for e in made["plugins"]}
            self.assertEqual(base64.b64decode(entries["radio"]["avatar"]), webp(128))
            self.assertNotIn("avatar", entries["chess"])
            shutil.move(TMP / "out/marketplace.json", TMP / "had.json")
            self.assertNotIn("avatar", listing("--number", 2, "--had", TMP / "had.json", artifact("radio", "1.0.1"))["plugins"][0])  # it has none any more
            for wrong in ({"avatar.webp": webp(129)}, {"avatar.webp": webp(128, b"x" * (16 << 10))}, {"avatar.webp": b"GIF89a"}, {}):
                inside = wrong
                self.assertIn("a WebP of 128 x 128", self.refused("--number", 1, artifact("radio", "1.0.0", avatar="avatar.webp")))
        finally:
            release.run = had

    def test_refused(self):
        one = artifact("radio", "1.0.0")
        self.assertIn("no https:// address", self.refused("--number", 1, "--url-base", "http://github.com/x", one))
        self.assertIn("no https:// address", self.refused("--number", 1, "--url", f"{one.name}=https://a@github.com/x", one))
        self.assertIn("no such file", self.refused("--number", 1, "--url", f"other.mender={GITHUB}/other.mender", one))
        self.assertIn("FILE=URL", self.refused("--number", 1, "--url", one.name, one))
        self.assertIn("not a host's name", self.refused("--number", 1, "--host", "objects.githubusercontent.com/x", one))
        self.assertIn("--schema 3", self.refused("--number", 1, "--schema", "2", "--host", "objects.githubusercontent.com", one))


def tar(members, gz=False):
    """A tar of (name, bytes, mtime), as mender-artifact writes its parts: each member with the hour it ran, and an owner."""
    out = io.BytesIO()
    with tarfile.open(fileobj=out, mode="w", format=tarfile.GNU_FORMAT) as t:
        for name, data, mtime in members:
            m = tarfile.TarInfo(name)
            m.size, m.mtime, m.uid, m.uname = len(data), mtime, 1000, "builder"
            t.addfile(m, io.BytesIO(data))
    return gzip.compress(out.getvalue(), mtime=members[0][2]) if gz else out.getvalue()


def made_at(hour):
    """An artifact of one plugin as mender-artifact writes it at that hour: the manifest sums the files, not the archives."""
    header = b"header of the same bytes at any hour"
    data = tar([("bundle", b"plugin chess 1.2.0\n", hour), ("ivx-plugin-chess-1.2.0-r0.corei7_64.rpm", b"rpm", hour - 5)], gz=True)
    return tar([("version", b'{"format": "mender", "version": 3}', hour), ("manifest", b"sums of version, header.tar.gz, bundle, rpm", hour),
                ("header.tar.gz", header, hour), ("data/0000.tar.gz", data, hour)])


def members(archive):
    with tarfile.open(fileobj=io.BytesIO(archive)) as t:
        return {m.name: (m.mtime, m.uname, t.extractfile(m).read()) for m in t}


class Artifact(unittest.TestCase):
    def test_two_runs_one_artifact(self):
        early, late = release.nobodys(made_at(1798000000)), release.nobodys(made_at(1798003600))
        self.assertEqual(early, late)
        outer = members(early)
        self.assertEqual({m[:2] for m in outer.values()}, {(release.STEADY, "root")})
        inner = members(gzip.decompress(outer["data/0000.tar.gz"][2]))
        self.assertEqual({m[:2] for m in inner.values()}, {(release.STEADY, "root")})
        # what the manifest sums stays as it was
        self.assertEqual(inner["bundle"][2], b"plugin chess 1.2.0\n")
        self.assertEqual(outer["header.tar.gz"][2], b"header of the same bytes at any hour")
        self.assertEqual(outer["manifest"][2], b"sums of version, header.tar.gz, bundle, rpm")

    def test_a_package_of_another_version_than_its_plugin_is_not_packed(self):
        args = types.SimpleNamespace(files=[pathlib.Path("a.rpm")], o=TMP, machine="x86_64", qt="6.12.0")
        had = release.run, release.manifest, release.plain
        release.manifest = lambda rpms: {"name": "chess", "version": "1.2.0"}
        release.plain = lambda files, there: sys.exit("packed")
        try:
            for version, says in (("0.1+git0+d43a1e016d", "an update could be the older one"), ("1.2.0", "packed")):
                release.run = lambda *what, **more: f"ivx-plugin-chess {version}" if "--qf" in what else "ivx-plugin-interface = 0123456789abcdef\n"
                with self.assertRaises(SystemExit) as stop:
                    release.plugin(args)
                self.assertIn(says, str(stop.exception.code))
        finally:
            release.run, release.manifest, release.plain = had

    def test_a_persons_package_is_its_folder_alone(self):
        had = release.run, release.manifest, release.write
        wrote = []
        release.write = lambda out, name, kind, files, meta=None: wrote.append((out.name, meta))
        rpm = TMP / "ivx-plugin-persona-elio-1.0.0-r0.noarch.rpm"
        rpm.parent.mkdir(parents=True, exist_ok=True)
        rpm.write_bytes(b"rpm")

        def pack(kind="persona", machine="any", qt=None, files="", requires=""):
            release.manifest = lambda rpms: {"name": "persona-elio", "version": "1.0.0", "kind": kind}
            release.run = lambda *what, **more: ("ivx-plugin-persona-elio 1.0.0" if "--qf" in what else requires if "--requires" in what
                                                 else f"{release.PLUGINS}persona-elio\n{release.PLUGINS}persona-elio/persona.md\n{files}")
            release.plugin(types.SimpleNamespace(files=[rpm], o=TMP, machine=machine, qt=qt))
        try:
            pack()
            self.assertEqual(wrote, [("ivx-plugin-persona-elio-1.0.0.any.mender", {"machine": "any"})])
            for why, wrong in {"--machine any": {"machine": "x86_64"}, "without --qt": {"qt": "6.12.0"}, "no other plugin's": {"kind": "service"},
                               "/usr/bin/x": {"files": "/usr/bin/x"}, "0123456789abcdef": {"requires": "ivx-plugin-interface = 0123456789abcdef"}}.items():
                with self.assertRaises(SystemExit) as no:
                    pack(**wrong)
                self.assertIn(why, str(no.exception.code))
            self.assertEqual(len(wrote), 1)
        finally:
            release.run, release.manifest, release.write = had

    def test_names_that_mender_artifact_takes(self):
        here = TMP / "plain"
        shutil.rmtree(here, ignore_errors=True)
        (here / "lay").mkdir(parents=True)
        yocto = here / "ivx-plugin-chess-0.1+git0+d7752cde0d-r5.0.corei7_64.rpm"
        yocto.write_bytes(b"its rpm")
        laid = release.plain([yocto], here / "lay")
        self.assertEqual([f.name for f in laid], ["ivx-plugin-chess-0.1_git0_d7752cde0d-r5.0.corei7_64.rpm"])
        self.assertEqual(laid[0].read_bytes(), b"its rpm")
        good = here / "ivx-plugin-chess-1.2.0-r0.corei7_64.rpm"
        good.write_bytes(b"x")
        self.assertEqual(release.plain([good], here / "lay"), [good])        # nothing copied
        twin = here / "ivx-plugin-chess-0.1_git0_d7752cde0d-r5.0.corei7_64.rpm"
        twin.write_bytes(b"other")
        with self.assertRaises(SystemExit) as no:
            release.plain([yocto, twin], here / "lay")
        self.assertIn("would have one name", str(no.exception.code))


if __name__ == "__main__":
    unittest.main()
