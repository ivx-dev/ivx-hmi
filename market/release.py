#!/usr/bin/env python3
"""One plugin's artifact, made from its packages. The release key signs it after this: not here.

    market/release.py plugin --machine x86_64 --qt 6.12.0 -o OUT PACKAGE.rpm...
        one plugin's packages -> OUT/ivx-plugin-NAME-VERSION.MACHINE.mender
    market/release.py plugin --machine any -o OUT PACKAGE.rpm
        the same of a person (`kind: persona`), which is files alone: one package for every car, of no Qt and no interface

Needs rpm, rpm2cpio, cpio, PyYAML, and mender-artifact on PATH or in MENDER_ARTIFACT. README.md has the format.
"""
import argparse
import gzip
import hashlib
import io
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile

import yaml

TOOL = os.environ.get("MENDER_ARTIFACT", "mender-artifact")
# The time in every member of what is written: the same artifact from the same packages, on any day (a release's CI gives the
# tagged commit's). mender-artifact writes the hour it ran, and has no word for another.
STEADY = int(os.environ.get("SOURCE_DATE_EPOCH") or 0)
PLUGINS = "/usr/share/ivx/plugins/"


def run(*what, **more):
    return subprocess.run([str(w) for w in what], check=True, capture_output=True, **more).stdout


def sum_of(file):
    return hashlib.sha256(pathlib.Path(file).read_bytes()).hexdigest()


def manifest(packages):
    """The plugin.yaml of the one plugin that these packages have."""
    found = []
    for rpm in packages:
        for f in run("rpm", "-qpl", rpm, text=True).split():
            if re.fullmatch(re.escape(PLUGINS) + "[^/]+/plugin.yaml", f):
                found.append(yaml.safe_load(run("cpio", "-i", "--quiet", "--to-stdout", "." + f, input=run("rpm2cpio", rpm))))
    if len(found) != 1:
        sys.exit(f"{len(found)} plugins in {', '.join(map(str, packages))}: one artifact has one")
    return found[0]


def side(webp):
    """(width, height) of a still WebP, by the format's three kinds; another: None. As IVI Core reads it (ivi-core/Plugin.cpp, isAvatar)."""
    if len(webp) < 30 or webp[:4] + webp[8:12] != b"RIFFWEBP":
        return None
    number = lambda at, size: int.from_bytes(webp[at:at + size], "little")
    if webp[12:16] == b"VP8 ":
        return number(26, 2) & 0x3FFF, number(28, 2) & 0x3FFF
    if webp[12:16] == b"VP8L":
        return 1 + (number(21, 4) & 0x3FFF), 1 + (number(21, 4) >> 14 & 0x3FFF)
    if webp[12:16] == b"VP8X" and not webp[20] & 2:
        return 1 + number(24, 3), 1 + number(27, 3)


def look_at_avatar(packages, its):
    """The small picture that the plugin.yaml names is one: the marketplace shows it before anything is installed."""
    if "avatar" not in its:
        return
    path = f".{PLUGINS}{its['name']}/avatar.webp"
    for rpm in packages:
        if path[1:] in run("rpm", "-qpl", rpm, text=True).split():
            data = run("cpio", "-i", "--quiet", "--to-stdout", path, input=run("rpm2cpio", rpm))
            if its["avatar"] == "avatar.webp" and side(data) == (128, 128) and len(data) <= 16 << 10:
                return
    sys.exit(f"{its['name']}: avatar: avatar.webp, a WebP of 128 x 128 at its top, of at most 16 KiB")


def nobodys(archive):
    """The same archive with root as every file's owner, and one time (STEADY): who built it, on which account and when, is nobody's
    to read in a public file, and two runs give the same bytes. The manifest's sums are of the files, not of their times."""
    out = io.BytesIO()
    with tarfile.open(fileobj=io.BytesIO(archive)) as old, tarfile.open(fileobj=out, mode="w", format=tarfile.GNU_FORMAT) as new:
        for m in old:
            data = old.extractfile(m).read() if m.isfile() else b""
            if m.name.startswith("data/"):
                data = gzip.compress(nobodys(gzip.decompress(data)), mtime=0)
            m.uid, m.gid, m.uname, m.gname, m.size, m.pax_headers, m.mtime = 0, 0, "root", "root", len(data), {}, STEADY
            new.addfile(m, io.BytesIO(data))
    return out.getvalue()


def write(out, name, kind, files, meta=None):
    with tempfile.TemporaryDirectory() as t:
        more = []
        if meta:
            (pathlib.Path(t) / "meta").write_text(json.dumps(meta))
            more = ["-m", f"{t}/meta"]
        run(TOOL, "write", "module-image", "-T", kind, "-n", name, "-t", "ivx", "-o", out, *(x for f in files for x in ("-f", f)), *more)
    # header.tar.gz stays as it is, since the manifest has its sum; the data's archive is summed by the files in it.
    out.write_bytes(nobodys(out.read_bytes()))
    run(TOOL, "validate", out)
    print(out)


def plain(files, there):
    """The packages under names that mender-artifact takes (letters, digits and ".,_-"; Yocto's have a "+"): the same files, the
    list names them so, and the car looks only at the list."""
    named = {}
    for f in files:
        name = re.sub(r"[^A-Za-z0-9.,_-]", "_", f.name)
        if name in named:
            sys.exit(f"{f.name} and {named[name].name} would have one name in the artifact: {name}")
        named[name] = f
    if all(f.name == name for name, f in named.items()):
        return list(files)
    for name, f in named.items():
        shutil.copyfile(f, there / name)
    return [there / name for name in named]


def plugin(a):
    its = manifest(a.files)
    look_at_avatar(a.files, its)
    name, version = its["name"], str(its["version"])
    for f in a.files:  # rpm on the car orders two builds by this version alone, so it is the plugin's own
        package, its_version = run("rpm", "-qp", "--qf", "%{NAME} %{VERSION}", f, text=True).split()
        if package.startswith("ivx-plugin-") and its_version != version:
            sys.exit(f"{f.name}: its package's version is {its_version}, and the plugin's is {version}: an update could be the older one to rpm")
    person = its.get("kind") == "persona"
    if person != (a.machine == "any") or person == bool(a.qt):
        sys.exit(f"{name}: a person's package is for --machine any, without --qt, and no other plugin's is")
    asked = {n for f in a.files for n in re.findall(r"^ivx-plugin-interface = ([0-9a-f]{16})$", run("rpm", "-qp", "--requires", f, text=True), re.M)}
    if person:
        beside = [p for f in a.files for p in run("rpm", "-qpl", f, text=True).split() if p != PLUGINS + name and not p.startswith(f"{PLUGINS}{name}/")]
        if asked or beside:
            sys.exit(f"{name} {version}: a person is files in its own folder, and asks for no plugin interface: {' '.join([*asked, *beside])}")
    elif len(asked) != 1:  # what it was built with, by its own word: never what this checkout has
        sys.exit(f"{name} {version}: its packages ask for {len(asked)} plugin interfaces, and need one")
    with tempfile.TemporaryDirectory() as t:
        files = plain(a.files, pathlib.Path(t))
        listed = pathlib.Path(t) / "bundle"
        listed.write_text(f"plugin {name} {version}\n" + "".join(
            f"package {run('rpm', '-qp', '--qf', '%{NAME} %{VERSION}-%{RELEASE}', f, text=True)} {sum_of(f)} {f.name}\n" for f in files))
        write(a.o / f"ivx-plugin-{name}-{version}.{a.machine}.mender", f"ivx-plugin-{name}-{version}", "ivx-plugin", [listed, *files],
              {"machine": a.machine} if person else {"machine": a.machine, "qt": a.qt, "interface": asked.pop()})


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(required=True)
    one = sub.add_parser("plugin")
    one.add_argument("--machine", required=True, choices=["x86_64", "aarch64", "any"])
    one.add_argument("--qt")
    one.set_defaults(do=plugin)
    one.add_argument("-o", required=True, type=pathlib.Path)
    one.add_argument("files", nargs="+", type=pathlib.Path)
    a = p.parse_args()
    a.o.mkdir(parents=True, exist_ok=True)
    a.do(a)


if __name__ == "__main__":
    main()
