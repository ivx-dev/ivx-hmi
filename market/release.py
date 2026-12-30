#!/usr/bin/env python3
"""What the marketplace's server has, made from packages. Two steps, and after each the release key signs what it wrote: not here.

    market/release.py plugin --machine x86_64 --qt 6.12.0 -o OUT PACKAGE.rpm...
        one plugin's packages -> OUT/ivx-plugin-NAME-VERSION.MACHINE.mender
    market/release.py plugin --machine any -o OUT PACKAGE.rpm
        the same of a person (`kind: persona`), which is files alone: one package for every car, of no Qt and no interface
    market/release.py listing --number N [--days N] [--had marketplace.json] [--drop NAME]... [--schema 2|3]
                              [--url-base URL | --url FILE=URL...] [--host HOST]... -o OUT [PLUGIN.mender...]
        the signed ones -> OUT/marketplace.json and OUT/marketplace.mender. --had: the listing until now, whose versions stay in it.
        --days: when it ends, a year if not said. A new one is signed before that: market/ends.py says when.
        --drop: a plugin of that one which goes. It is offered no more; a car that has it keeps it.
        --url-base, --url: schema 3, where each package given is: BASE/FILE, or the URL named for that file (a GitHub release's
        asset). --host: schema 3, a host that a package's address may send the car on to, once (GitHub's object host).
        --schema: 3 when any of those is given, else 2, which every car reads; a schema 2 listing has no addresses.

A listed version never changes: another file for one that --had has is refused. Without an address the .mender files lie on the
server beside the listing.
Needs rpm, rpm2cpio, cpio, PyYAML, and mender-artifact on PATH or in MENDER_ARTIFACT. README.md has the format.
"""
import argparse
import base64
import urllib.parse
import datetime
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
CATEGORIES = [
    {"name": "persons", "title": "Persons"}, {"name": "skills", "title": "Skills"}, {"name": "services", "title": "Services"}, {"name": "management", "title": "Management"}]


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


def avatar(packages, its):
    """The small picture that the plugin.yaml names, for the listing: the marketplace shows it before anything is installed."""
    if "avatar" not in its:
        return None
    path = f".{PLUGINS}{its['name']}/avatar.webp"
    for rpm in packages:
        if path[1:] in run("rpm", "-qpl", rpm, text=True).split():
            data = run("cpio", "-i", "--quiet", "--to-stdout", path, input=run("rpm2cpio", rpm))
            if its["avatar"] == "avatar.webp" and side(data) == (128, 128) and len(data) <= 16 << 10:
                return base64.b64encode(data).decode()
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
    avatar(a.files, its)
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


# The keys under `system` as old as the interface number; any other is younger, and a car whose IVI Core does not know it refuses the
# plugin. The listing names those that a version uses ("keys"), and the store offers it only where they are known (Market.cpp).
OLDEST_SYSTEM_KEYS = {"services", "folders", "memory_mb"}


def younger_keys(its):
    return sorted("system." + k for k in (its.get("system") or {}) if k not in OLDEST_SYSTEM_KEYS)


HOST = re.compile(r"[a-z0-9]([a-z0-9-]*[a-z0-9])?(\.[a-z0-9]([a-z0-9-]*[a-z0-9])?)*")


def addresses(a):
    """file name -> its https:// address, of --url-base and --url; and the schema, hosts and all."""
    named = {}
    for one in a.url:
        file, _, url = one.partition("=")
        if not url:
            sys.exit(f"--url {one}: FILE=URL")
        named[file] = url
    if a.url_base:
        named |= {f.name: a.url_base.rstrip("/") + "/" + urllib.parse.quote(f.name) for f in a.files}
    for file, url in named.items():
        its = urllib.parse.urlsplit(url)
        if its.scheme != "https" or not its.hostname or its.username or its.fragment:
            sys.exit(f"{file}: {url} is no https:// address")
        if file not in {f.name for f in a.files}:
            sys.exit(f"--url {file}: no such file is given")
    for host in a.host:
        if not HOST.fullmatch(host):
            sys.exit(f"--host {host}: not a host's name")
    schema = a.schema or (3 if named or a.host else 2)
    if schema == 2 and (named or a.host):
        sys.exit("a schema 2 listing has no addresses and no hosts: --schema 3")
    return named, schema


def listing(a):
    named, schema = addresses(a)
    had = json.loads(a.had.read_text()) if a.had else {"number": 0, "plugins": []}
    if a.number <= had["number"]:
        sys.exit(f"the number has to be above {had['number']}")
    plugins = {p["name"]: p for p in had["plugins"]}
    for name in a.drop:
        if not plugins.pop(name, None):
            sys.exit(f"there is no {name} to drop in the listing until now")
    if not a.files and not a.drop:
        sys.exit("a listing needs a plugin's file, or a plugin to drop")
    for file in a.files:
        with tempfile.TemporaryDirectory() as t:
            run(TOOL, "dump", "--files", f"{t}/files", "--meta-data", f"{t}/meta", file)
            rpms = sorted(pathlib.Path(t, "files").glob("*.rpm"))
            its = manifest(rpms)
            picture = avatar(rpms, its)
            meta = json.loads(next(pathlib.Path(t, "meta").iterdir()).read_text())
        entry = plugins.setdefault(its["name"], {"name": its["name"], "versions": []})
        entry |= {"category": its.get("category", "skills"), "description": its.get("description", ""),
                  "preinstalled": its.get("preinstalled", False), "removable": its.get("removable", True)}
        entry.pop("avatar", None)
        entry.pop("title", None)
        if name := (its.get("view") or {}).get("title"):  # its name for a person; one without a view has none
            entry["title"] = name
        if picture:
            entry["avatar"] = picture
        needs = {**{k: meta[k] for k in ("interface", "qt") if k in meta}, "needs": its.get("needs", []),
                 "services": [s["name"] for s in (its.get("system") or {}).get("services", [])]}
        if keys := younger_keys(its):  # only when it has some: a version listed before keys were told stays the same
            needs["keys"] = keys
        package = {"machine": meta["machine"], "file": file.name, "size": file.stat().st_size, "sha256": sum_of(file)}
        if file.name in named:
            package["url"] = named[file.name]
        same = [v for v in entry["versions"] if v["version"] == str(its["version"])]
        if not same:
            entry["versions"].append({"version": str(its["version"]), **needs, "packages": [package]})
        elif {k: v for k, v in same[0].items() if k not in ("version", "packages")} != needs or any(p["machine"] == package["machine"] and p != package for p in same[0]["packages"]):
            sys.exit(f"{its['name']} {its['version']} is listed already, and is another: give it a new version")
        elif package not in same[0]["packages"]:
            same[0]["packages"].append(package)
        plugins[its["name"]] = entry
    today = datetime.datetime.now(datetime.timezone.utc).date()
    out = a.o / "marketplace.json"
    whole = {"schema": schema, "number": a.number, "valid_until": str(today + datetime.timedelta(days=a.days)), "categories": CATEGORIES}
    if schema == 3:
        whole["hosts"] = sorted(set(had.get("hosts", [])) | set(a.host))
    else:  # every car reads it, and takes each package from beside it
        for entry in plugins.values():
            for version in entry["versions"]:
                for package in version["packages"]:
                    package.pop("url", None)
    out.write_text(json.dumps(whole | {"plugins": [plugins[n] for n in sorted(plugins)]}, indent=1) + "\n")
    write(a.o / "marketplace.mender", f"marketplace-{today:%Y%m%d}", "ivx-marketplace", [out])


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(required=True)
    one = sub.add_parser("plugin")
    one.add_argument("--machine", required=True, choices=["x86_64", "aarch64", "any"])
    one.add_argument("--qt")
    one.set_defaults(do=plugin)
    all_ = sub.add_parser("listing")
    all_.add_argument("--number", required=True, type=int)
    all_.add_argument("--days", type=int, default=365)
    all_.add_argument("--had", type=pathlib.Path)
    all_.add_argument("--drop", action="append", default=[], metavar="NAME")
    all_.add_argument("--schema", type=int, choices=[2, 3])
    where = all_.add_mutually_exclusive_group()
    where.add_argument("--url-base", metavar="URL")
    where.add_argument("--url", action="append", default=[], metavar="FILE=URL")
    all_.add_argument("--host", action="append", default=[], metavar="HOST")
    all_.set_defaults(do=listing)
    for s in (one, all_):
        s.add_argument("-o", required=True, type=pathlib.Path)
        s.add_argument("files", nargs="+" if s is one else "*", type=pathlib.Path)
    a = p.parse_args()
    a.o.mkdir(parents=True, exist_ok=True)
    a.do(a)


if __name__ == "__main__":
    main()
