"""market/release.py: a plugin's artifact, the same bytes from two runs, and packages whose file names mender-artifact would refuse.

mender-artifact, rpm and PyYAML stand aside.
"""
import gzip
import importlib.util
import io
import os
import pathlib
import shutil
import sys
import tarfile
import types
import unittest

RELEASE = pathlib.Path(__file__).resolve().parents[2] / "market/release.py"
TMP = pathlib.Path(os.environ.get("TEST_TMPDIR", "/tmp")) / "release"

sys.modules.setdefault("yaml", types.ModuleType("yaml"))
spec = importlib.util.spec_from_file_location("release", RELEASE)
release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release)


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

    def test_a_small_picture_is_one(self):
        def webp(width, more=b""):
            return b"RIFF....WEBPVP8X....\0\0\0\0" + (width - 1).to_bytes(3, "little") + (127).to_bytes(3, "little") + more
        had, inside = release.run, {}
        release.run = lambda *what, **more: "".join(f"{release.PLUGINS}radio/{name}\n" for name in inside) if what[0] == "rpm" else inside["avatar.webp"] if what[0] == "cpio" else b""
        radio = {"name": "radio", "avatar": "avatar.webp"}
        try:
            release.look_at_avatar(["a.rpm"], {"name": "radio"})  # it names none
            inside = {"avatar.webp": webp(128)}
            release.look_at_avatar(["a.rpm"], radio)
            for wrong in ({"avatar.webp": webp(129)}, {"avatar.webp": webp(128, b"x" * (16 << 10))}, {"avatar.webp": b"GIF89a"}, {}):
                inside = wrong
                with self.assertRaises(SystemExit) as no:
                    release.look_at_avatar(["a.rpm"], radio)
                self.assertIn("a WebP of 128 x 128", str(no.exception.code))
        finally:
            release.run = had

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
