#!/usr/bin/env python3
"""ivx-plugind with the real ivx-bundle, rpm and mender-artifact, over artifacts that release.py makes. By hand, not in CI: the two halves
have tests of their own (//tests/market; meta-ivx-emu tests/ivx-update-modules/host.py), and this shows that they speak the same language.

    scripts/bazel build //market:market && MENDER_ARTIFACT=... python3 market/whole.py META_IVX_EMU [PERSON.rpm]

META_IVX_EMU is a checkout of that layer, whose test has the played car. PERSON.rpm: the package of somebody who stands in for Nina, taken in and out too. Needs bwrap, rpmbuild, socat.
"""
import json
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(pathlib.Path(sys.argv[1]).resolve() / "tests/ivx-update-modules"))
import host   # noqa: E402

D, QT = "0123456789abcdef", "6.12.0"
binary = (ROOT / "bazel-bin/market/ivx-plugind").resolve() if (ROOT / "bazel-bin").exists() else pathlib.Path(
    subprocess.run([ROOT / "scripts/bazel", "info", "bazel-bin"], cwd=ROOT, check=True, capture_output=True, text=True).stdout.strip()) / "market/ivx-plugind"
binary = binary.resolve()
said = subprocess.run(["readelf", "-dl", binary], check=True, capture_output=True, text=True).stdout
libs = [x for x in re.search(r"runpath: \[(.*)\]", said)[1].split(":") if x]
loader = re.search(r"interpreter: (.*)\]", said)[1]
sdk = pathlib.Path(loader).parent           # the C library that belongs to it
libs += [str(sdk), str(sdk.parent / "usr/lib")]


class Car(host.Car):
    def sh(self, command):          # with the program and its libraries beside the played car
        real = subprocess.run

        def also(args, **more):
            if args[0] == "bwrap":
                at = args.index("--clearenv")
                own = [x for f in {str(binary), loader, *libs, *(str(pathlib.Path(p).resolve()) for p in (loader, *libs))} for x in ("--ro-bind", f, f)]
                args = [*args[:at], *own, *args[at:]]
            return real(args, **more)
        host.subprocess.run = also
        try:
            return super().sh(command)
        finally:
            host.subprocess.run = real

    def ask(self, do, name=None):
        request = json.dumps({"do": do} | ({"name": name} if name else {}))
        # By its own loader: the programs that it starts are the played car's, with theirs.
        start = self.at / "bin/plugind"
        start.write_text(f"#!/bin/sh\nLC_ALL=C.UTF-8 exec {loader} --library-path {':'.join(libs)} {binary} --scheme file --user root --bundle /car/ivx-bundle --platform /etc/ivx/platform.yaml\n")
        start.chmod(0o755)
        r = self.sh(f"rm -f /tmp/s; socat -t 60 UNIX-LISTEN:/tmp/s EXEC:/car/plugind & while [ ! -S /tmp/s ]; do /usr/bin/sleep 0.05; done; echo '{request}' | socat -t 60 - UNIX:/tmp/s; wait")
        if r.returncode or not r.stdout.strip():
            sys.exit("no answer:\n" + self.said[-3000:])
        return json.loads(r.stdout.splitlines()[-1])


def built(package):
    """The played packages as the recipes make them: the shell has the plugin interface, and each plugin asks for it."""
    def made(out, name, version, how="good", needs="", files=(), gives="", pre=""):
        said = f"ivx-plugin-interface = {D}"
        if name == "ivx-system-ui":
            gives = ",".join(filter(None, (gives, said)))
        elif name.startswith("ivx-plugin-"):
            needs = ",".join(filter(None, (needs, said)))
        return package(out, name, version, how, needs, files, gives, pre)
    return made


def main():
    host.package, shown = built(host.package), host.shown
    host.shown = lambda *a, head="", **k: shown(*a, head=head if k.get("alone") else f"Requires: ivx-plugin-interface = {D}\n{head}", **k)
    with tempfile.TemporaryDirectory() as t:
        out = pathlib.Path(t) / "shop"
        shop = host.Shop(out)
        server, had, number = pathlib.Path(t) / "server", [], 0

        def release(*args):
            subprocess.run([sys.executable, ROOT / "market/release.py", *map(str, args)], check=True, env={**host.os.environ, "MENDER_ARTIFACT": host.ARTIFACT})

        def sign(f):
            subprocess.run([host.ARTIFACT, "sign", f, "-k", out / "release.key"], check=True, capture_output=True)

        def publish(*rpms, keep=True, build=("--machine", "x86_64", "--qt", QT)):
            nonlocal number, had
            number += 1
            new = pathlib.Path(t) / f"new{number}"
            for rpm in rpms:
                release("plugin", *build, "-o", new, rpm)
            files = sorted(new.glob("*.mender"))
            for f in files:
                sign(f)
            release("listing", "--number", number, *(had if keep else []), "-o", new, *files)
            sign(new / "marketplace.mender")
            shutil.copytree(new, server, dirs_exist_ok=True)
            had = ["--had", new / "marketplace.json"]
            shutil.copytree(server, car.at / "var/server", dirs_exist_ok=True)

        car = Car(shop, host.MODULE, pathlib.Path(t) / "car")
        for f, text in {"marketplace.json": '{"server": "file:///var/server"}', "platform.yaml": f"build: x\nmachine: x86_64\nqt: {QT}\nfacilities: []\n"}.items():
            (car.at / "etc").joinpath(f).write_text(text)
        (car.at / "share-ivx/INTERFACE").write_text(D + "\n")
        # The played car keeps its vehicle folder below /etc/ivx; and its own plugins say no version, as the test's.
        chess = {v: out / f"rpms/noarch/ivx-plugin-chess-{v}-r0.noarch.rpm" for v in ("1.1.0", "1.2.0")}
        radio = out / "one/rpms/noarch/ivx-plugin-radio-1.1.0-r0.noarch.rpm"

        def check(what, good):
            print("PASS" if good else "FAIL", what)
            if not good:
                sys.exit(car.said[-6000:])

        publish(chess["1.1.0"], radio)
        got = car.ask("refresh")
        check(f"the listing is taken: {got}", got["done"])
        now = car.ask("now")
        check("both are offered", {p["name"]: p["version"] for p in now["plugins"]} == {"chess": "1.1.0", "radio": "1.1.0"} and now["valid"] and now["number"] == 1)
        got = car.ask("install", "chess")
        check(f"install: {got}", got == {"done": True, "said": "chess 1.1.0 installed"} and car.has()["chess"] == "1.1.0")
        publish(chess["1.2.0"])
        check("the next listing", car.ask("refresh")["done"])
        got = car.ask("install", "chess")
        check(f"update: {got}", got["done"] and car.has()["chess"] == "1.2.0")
        check("the same again is refused", car.ask("install", "chess")["said"] == "chess 1.2.0 is the newest there is")
        (car.at / "var/play/car").write_text("RUNNING\n")
        check("not while driving", car.ask("remove", "chess")["said"] == "only while the car is parked")
        (car.at / "var/play/car").write_text("PARKED\n")
        (car.at / "var/lib/ivx/bundles/mark").write_text("b1 b2\n")
        got = car.ask("remove", "chess")
        check(f"an update is at work: {got}", got == {"done": False, "said": "an update is being laid"})
        (car.at / "var/lib/ivx/bundles/mark").unlink()
        got = car.ask("remove", "chess")
        check(f"remove: {got}", got["done"] and "chess" not in car.has() and not (car.at / "var/lib/ivx-plugin-state/chess").exists())
        check("install it again", car.ask("install", "chess")["done"] and car.one("mine")[1] == "added chess 1.2.0\n")
        if sys.argv[2:]:
            name, version = subprocess.run(["rpm", "-qp", "--qf", "%{NAME} %{VERSION}", sys.argv[2]], check=True, capture_output=True, text=True).stdout.removeprefix("ivx-plugin-").split()
            publish(pathlib.Path(sys.argv[2]), build=("--machine", "any"))
            check("the listing with a person", car.ask("refresh")["done"])
            row = next(p for p in car.ask("now")["plugins"] if p["name"] == name)
            check(f"the person is offered, with a picture: {row['about']}", row["version"] == version and row["category"] == "persons" and row["avatar"])
            check("the person comes", car.ask("install", name)["done"] and car.has()[name] == version and (car.at / f"share-ivx/plugins/{name}/persona.md").is_file())
            check("with no user", f"ivx-{name}" not in (car.at / "passwd").read_text())
            check("the person goes", car.ask("remove", name)["done"] and name not in car.has() and not (car.at / f"share-ivx/plugins/{name}").exists())
        publish(radio, keep=False)
        got = car.ask("refresh")
        check(f"it vanishes from the listing and from the car, without a word: {got}", got["said"] == "the marketplace is up to date" and "chess" not in car.has() and "radio" in car.has())
        server.joinpath("marketplace.mender").write_bytes((out / "single/liststranger.mender").read_bytes())
        shutil.copytree(server, car.at / "var/server", dirs_exist_ok=True)
        got = car.ask("refresh")
        check(f"a stranger's listing: {got}", not got["done"] and "not signed by this fleet" in got["said"])


main()
