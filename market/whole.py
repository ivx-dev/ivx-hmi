#!/usr/bin/env python3
"""ivx-plugind with the real ivx-bundle, rpm and mender-artifact, and the ground station's real depot service, over artifacts that release.py makes. By hand, not
in CI: each has tests of its own (//tests/market; meta-ivx-emu tests/ivx-update-modules/host.py; theia-depot tests/), and this shows that they speak the same language.

    scripts/bazel build //market:market && MENDER_ARTIFACT=... PYTHON market/whole.py META_IVX_EMU THEIA_DEPOT

META_IVX_EMU, THEIA_DEPOT: checkouts, whose tests have the played car, and the stand-ins for the station's store, its update server and its signer. PYTHON: one with theia-depot's
requirements and pytest. The helper with the car's token is played too, by curl. Needs bwrap, rpmbuild, socat, curl, openssl, and a python3 with PyYAML for release.py.
"""
import hashlib
import http.server
import importlib
import json
import pathlib
import re
import shutil
import ssl
import subprocess
import sys
import tempfile
import threading
import urllib.error
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(pathlib.Path(sys.argv[1]).resolve() / "tests/ivx-update-modules"))
import host   # noqa: E402
DEPOT = pathlib.Path(sys.argv[2]).resolve()
sys.path[:0] = [str(DEPOT), str(DEPOT / "tests")]

D, QT = "0123456789abcdef", "6.12.0"
binary = (ROOT / "bazel-bin/market/ivx-plugind").resolve() if (ROOT / "bazel-bin").exists() else pathlib.Path(
    subprocess.run([ROOT / "scripts/bazel", "info", "bazel-bin"], cwd=ROOT, check=True, capture_output=True, text=True).stdout.strip()) / "market/ivx-plugind"
binary = binary.resolve()
said = subprocess.run(["readelf", "-dl", binary], check=True, capture_output=True, text=True).stdout
libs = [x for x in re.search(r"runpath: \[(.*)\]", said)[1].split(":") if x]
loader = re.search(r"interpreter: (.*)\]", said)[1]
sdk = pathlib.Path(loader).parent           # the C library that belongs to it
libs += [str(sdk), str(sdk.parent / "usr/lib")]
beside = [str(pathlib.Path(x).parent / "plugins") for x in libs if x.endswith("/qt/lib")]     # Qt's way to TLS


class Car(host.Car):
    def sh(self, command):          # with the program and its libraries beside the played car
        real = subprocess.run

        def also(args, **more):
            if args[0] == "bwrap":
                at = args.index("--clearenv")
                own = [x for f in {str(binary), loader, *libs, *(str(pathlib.Path(p).resolve()) for p in (loader, *libs, *beside))} | set(beside) for x in ("--ro-bind", f, f)]
                args = [*args[:at], *own, "--share-net", *args[at:]]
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
        start.write_text(f"#!/bin/sh\nLC_ALL=C.UTF-8 QT_PLUGIN_PATH={':'.join(beside)} exec {loader} --library-path {':'.join(libs)} {binary} --scheme file --user root --bundle /car/ivx-bundle --platform /etc/ivx/platform.yaml\n")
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


class Front(http.server.ThreadingHTTPServer):
    """The station's one door: the depot service, and the store's objects by their links, a part at a time as S3 gives them."""
    daemon_threads = True

    def __init__(self, at, objects):
        super().__init__(("127.0.0.1", 0), Door)
        self.objects, self.depot, self.breaks, self.ranges = objects, "", [], []       # depot: its address; none: this station has no depot. breaks: how many bytes the next loads get
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=station", "-addext", "subjectAltName=IP:127.0.0.1",
                        "-keyout", at / "key.pem", "-out", at / "cert.pem"], check=True, capture_output=True)
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(at / "cert.pem", at / "key.pem")
        self.socket = tls.wrap_socket(self.socket, server_side=True)
        threading.Thread(target=self.serve_forever, daemon=True).start()


class Door(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def do_GET(self):
        path, status, more = self.path.split("?")[0], 200, {}
        if path.startswith("/depot/"):
            status, more, body = self.passed_on()
        elif (body := self.server.objects.get(path[1:])) is None:
            status, body = 404, b""
        elif said := self.headers.get("Range"):
            self.server.ranges.append(said)
            status, body = 206, body[int(said.removeprefix("bytes=").rstrip("-")):]
        self.send_response(status)
        for key, value in {**more, "Content-Length": len(body)}.items():
            self.send_header(key, str(value))
        self.end_headers()
        self.wfile.write(body[:self.server.breaks.pop(0)] if status in (200, 206) and not path.startswith("/depot/") and self.server.breaks else body)

    def passed_on(self):
        if not self.server.depot:
            return 404, {}, b""

        class Stay(urllib.request.HTTPRedirectHandler):
            def redirect_request(self, *a):
                return None
        try:
            r = urllib.request.build_opener(Stay).open(urllib.request.Request(self.server.depot + self.path, headers={"Authorization": self.headers.get("Authorization", "")}), timeout=20)
        except urllib.error.HTTPError as e:
            r = e
        return r.status, {k: r.headers[k] for k in ("Location",) if r.headers[k]}, r.read()


HELPER = """#!/bin/sh
# meta-ivx-emu's ivx-update/station, played: the car's token, and one line in.
read -r what path
[ "$what" = GET ] || exit 6
code=$(curl -s --max-time 20 --cacert /etc/ivx/station.pem -H "Authorization: Bearer $(cat /etc/ivx/station.token)" -o /tmp/body -w '%{http_code} %{redirect_url}' "@@$path") || exit 4
echo "${code%% *}"
if [ "${code%% *}" = 302 ]; then echo "${code#* }"; echo "ca /etc/ivx/station.pem"; else cat /tmp/body; fi
"""


class Station:
    """gs-depot as it is, with its own tests' stand-ins."""

    def __init__(self, at):
        import stand_ins
        import test_depot
        import uvicorn
        self.store = stand_ins.Store()
        self.front = Front(at, self.store.objects)
        self.url = f"https://127.0.0.1:{self.front.server_port}"
        host.os.environ |= {"S3_ENDPOINT": self.store.url, "S3_ACCESS_KEY": "depot", "S3_SECRET_KEY": "its-own", "GS_DEPOT_PUBLIC": self.url}
        app, who = importlib.import_module("gs_depot.app"), importlib.import_module("gs_depot.who")
        self.form, self.token, who.transport = importlib.import_module("gs_depot.form"), test_depot.token("id-car-1"), test_depot.Deviceauth()
        self.server = uvicorn.Server(uvicorn.Config(app.app, host="127.0.0.1", port=0, log_level="error"))
        threading.Thread(target=self.server.run, daemon=True).start()
        while not self.server.started:
            threading.Event().wait(0.05)
        self.address = f"http://127.0.0.1:{self.server.servers[0].sockets[0].getsockname()[1]}"

    def put(self, file, about, state="released", remove=False, units=()):
        """As the station's gs-api stores a signed file, and as an operator then says who is offered it."""
        by, data = {"name": "alice", "role": "operator"}, file.read_bytes()
        name, version, machine = re.fullmatch(r"ivx-plugin-(.+)-([0-9.]+)\.(\w+)\.mender", file.name).groups()
        asset = self.form.said({"kind": "plugin", "name": name, "version": version, "machine": machine, "about": about, "source": {"repository": "https://code.example/" + name, "commit": "c" * 40}})
        asset = self.form.new("main", asset, {"file": file.name, "artifact": f"ivx-plugin-{name}-{version}", "size": len(data), "sha256": hashlib.sha256(data).hexdigest(), "manifest_sha256": "0" * 64}, None, "2026-12-30T08:00:00+00:00", by)
        at = f"theia-depot/main/{self.form.place(asset)}/"
        self.store.objects[at + file.name] = data
        self.store.objects[at + "asset.json"] = json.dumps(self.form.with_state(asset, state, list(units), remove, "2026-12-30T09:00:00+00:00", by)).encode()


def main():
    host.package, shown = built(host.package), host.shown
    host.shown = lambda *a, head="", **k: shown(*a, head=head if k.get("alone") else f"Requires: ivx-plugin-interface = {D}\n{head}", **k)
    with tempfile.TemporaryDirectory() as t:
        t = pathlib.Path(t)
        out = t / "shop"
        shop, station = host.Shop(out), Station(t)

        def release(*args):
            subprocess.run(["python3", ROOT / "market/release.py", *map(str, args)], check=True, env={**host.os.environ, "MENDER_ARTIFACT": host.ARTIFACT})

        def signed(rpm):
            new = pathlib.Path(tempfile.mkdtemp(dir=t))
            release("plugin", "--machine", "x86_64", "--qt", QT, "-o", new, rpm)
            file, = new.glob("*.mender")
            subprocess.run([host.ARTIFACT, "sign", file, "-k", out / "release.key"], check=True, capture_output=True)
            return file

        car = Car(shop, host.MODULE, t / "car")
        for f, text in {"marketplace.json": '{"server": "file:///var/server"}', "platform.yaml": f"build: x\nmachine: x86_64\nqt: {QT}\nfacilities: []\n", "station.token": station.token,
                        "station.pem": (t / "cert.pem").read_text()}.items():
            (car.at / "etc").joinpath(f).write_text(text)
        (car.at / "share-ivx/INTERFACE").write_text(D + "\n")
        (car.at / "libexec/ivx-update").mkdir()
        (car.at / "libexec/ivx-update/station").write_text(HELPER.replace("@@", station.url))
        (car.at / "libexec/ivx-update/station").chmod(0o755)
        # The played car's own plugins say no version, as the test's.
        chess = {v: signed(out / f"rpms/noarch/ivx-plugin-chess-{v}-r0.noarch.rpm") for v in ("1.1.0", "1.2.0")}
        about = {"description": "A game for two", "category": "games", "removable": True, "needs": [], "services": [], "interface": D, "qt": QT}

        def check(what, good):
            print("PASS" if good else "FAIL", what, flush=True)
            if not good:
                sys.exit(car.said[-6000:])

        # A station without a depot: the signed listing, as before.
        release("listing", "--number", 1, "-o", car.at / "var/server", chess["1.1.0"])
        subprocess.run([host.ARTIFACT, "sign", car.at / "var/server/marketplace.mender", "-k", out / "release.key"], check=True, capture_output=True)
        shutil.copy(chess["1.1.0"], car.at / "var/server")
        got, now = car.ask("refresh"), car.ask("now")
        check(f"no depot yet, the listing is taken: {got}", got["done"] and now["number"] == 1 and {p["name"]: p["version"] for p in now["plugins"]} == {"chess": "1.1.0"})
        got = car.ask("install", "chess")
        check(f"install from the listing: {got}", got == {"done": True, "said": "chess 1.1.0 installed"} and car.has()["chess"] == "1.1.0")

        # The depot answers.
        station.front.depot = station.address
        station.put(chess["1.1.0"], about)
        station.put(chess["1.2.0"], about, "trial", units=["car-2"])
        got, now = car.ask("refresh"), car.ask("now")
        check(f"the depot's catalogue: {got}", got["done"] and now["valid"] and now["number"] == 0 and [(p["name"], p["version"], p["about"], p["category"]) for p in now["plugins"]] == [("chess", "1.1.0", "A game for two", "games")]
              and not (car.at / "var/lib/ivx/market/listing.json").exists())
        station.put(chess["1.2.0"], about, "trial", units=["car-1"])
        size = chess["1.2.0"].stat().st_size
        station.front.breaks[:] = [size // 3, size // 3]
        check("on trial in this car", car.ask("refresh")["done"])
        got = car.ask("install", "chess")
        check(f"update, with two breaks, going on at {station.front.ranges}: {got}", got == {"done": True, "said": "chess 1.2.0 installed"} and car.has()["chess"] == "1.2.0" and
              station.front.ranges == [f"bytes={size // 3}-", f"bytes={size // 3 * 2}-"])
        check("the same again is refused", car.ask("install", "chess")["said"] == "chess 1.2.0 is the newest there is")
        station.put(chess["1.2.0"], about, "withdrawn")
        check("withdrawn, without the word that it goes: it stays", car.ask("refresh")["done"] and car.has()["chess"] == "1.2.0" and car.one("mine")[1] == "added chess 1.2.0\n")
        station.put(chess["1.2.0"], about, "withdrawn", remove=True)
        (car.at / "var/play/car").write_text("RUNNING\n")
        check("withdrawn, to be removed: not while driving", car.ask("refresh")["done"] and car.has()["chess"] == "1.2.0")
        (car.at / "var/play/car").write_text("PARKED\n")
        check("and parked it is gone, with what it kept", car.ask("refresh")["done"] and "chess" not in car.has() and not (car.at / "var/lib/ivx-plugin-state/chess").exists())
        (car.at / "etc/station.token").write_text("another")
        got = car.ask("refresh")
        check(f"a token that the station does not know: {got}", got == {"done": False, "said": "this car is not signed in to its ground station"} and car.ask("now")["valid"])
        (car.at / "etc/station.token").write_text(station.token)
        station.front.depot = ""
        got = car.ask("refresh")
        check(f"the depot is away again, and the listing counts for nothing: {got}", got == {"done": False, "said": "the ground station doesn't answer"} and car.ask("now")["number"] == 0)


main()
