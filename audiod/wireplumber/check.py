#!/usr/bin/env python3
"""The microphone's hold on an image's own PipeWire and session manager, without the car and without a sound device.

  audiod/wireplumber/check.py ROOT CAPTURE_GRAPH_CHECK [CASE...]

ROOT: a folder with the image's packages unpacked (pipewire*, wireplumber*, their libraries, bash, coreutils and the
image's /etc/pipewire and /etc/wireplumber). CAPTURE_GRAPH_CHECK: //audio:capture_graph_check. A tone stands in for the
microphone, a null sink for the speakers. By hand: CI has no image. Each case looks at the graph's links and at the samples
that a recorder wrote; the sandbox has no network, no device and no other process's sound."""
import array, json, os, pathlib, shutil, signal, subprocess, sys, tempfile, time

HERE = pathlib.Path(__file__).resolve().parent
RIG = """context.properties = { support.dbus = false }
context.spa-libs = { audiotestsrc = audiotestsrc/libspa-audiotestsrc }
context.objects = [
  { factory = adapter args = { factory.name = audiotestsrc node.name = rig-mic media.class = Audio/Source audio.position = [ MONO ]
      priority.session = 2000 priority.driver = 2000 node.pause-on-idle = false } }
  { factory = adapter args = { factory.name = support.null-audio-sink node.name = rig-sink media.class = Audio/Sink audio.position = [ FL FR ]
      priority.session = 1000 priority.driver = 1000 } }
]
"""
MANAGER, APPLICATION = "pipewire-0-manager", "pipewire-0"
NOT_ACTIVATED, MUTED, FAILED, TAKEN_BY_MUTE, NO_DEVICE = 8, 3, 15, 11, 4


class Rig:
    def __init__(self, root, checker):
        self.root, self.checker = root, checker
        self.run = pathlib.Path(tempfile.mkdtemp(prefix="ivx-ear."))
        (self.run / "rig.conf").write_text(RIG)
        self.live = []

    def start(self, *command, socket=APPLICATION, out=None, **more):
        bind = lambda a, b: ["--ro-bind", str(a), b]
        box = ["bwrap", "--ro-bind", self.root, "/", "--dev", "/dev", "--proc", "/proc", "--tmpfs", "/tmp", "--tmpfs", "/run",
               "--bind", str(self.run), "/run/rig", "--tmpfs", "/etc/pipewire/pipewire.conf.d",
               *sum((bind(f, f"/etc/pipewire/pipewire.conf.d/{f.name}") for f in (pathlib.Path(self.root) / "etc/pipewire/pipewire.conf.d").iterdir()), []),
               *bind(self.run / "rig.conf", "/etc/pipewire/pipewire.conf.d/80-rig.conf"),
               "--tmpfs", "/usr/share/wireplumber/scripts/ivx",
               *sum((bind(f, f"/usr/share/wireplumber/scripts/ivx/{f.name}")  # every script of the image's: its settings ask for them
                     for f in (pathlib.Path(self.root) / "usr/share/wireplumber/scripts/ivx").iterdir() if f.name != "hold-capture.lua"), []),
               *bind(HERE / "hold-capture.lua", "/usr/share/wireplumber/scripts/ivx/hold-capture.lua"),
               "--tmpfs", "/etc/wireplumber/wireplumber.conf.d",
               *sum((bind(f, f"/etc/wireplumber/wireplumber.conf.d/{f.name}") for f in (pathlib.Path(self.root) / "etc/wireplumber/wireplumber.conf.d").iterdir()), []),
               *bind(HERE / "70-ivx-capture.conf", "/etc/wireplumber/wireplumber.conf.d/70-ivx-capture.conf"),
               *bind(self.checker, "/tmp/check"), "--unshare-net", "--die-with-parent", "--clearenv",
               "--setenv", "PATH", "/usr/bin:/bin", "--setenv", "PIPEWIRE_RUNTIME_DIR", "/run/rig", "--setenv", "XDG_RUNTIME_DIR", "/run/rig",
               "--setenv", "HOME", "/tmp", "--setenv", "PIPEWIRE_REMOTE", socket, "--setenv", "WIREPLUMBER_DEBUG", "s-ivx-capture:4,2"]
        with open(self.run / (out or "log"), "ab") as file:
            p = subprocess.Popen([*box, *command], stdout=more.pop("stdout", file), stderr=open(self.run / "log", "ab"), **more)
        self.live.append(p)
        return p

    def tool(self, *command, socket=MANAGER):
        return self.start(*command, socket=socket, stdout=subprocess.PIPE).communicate(timeout=10)[0].decode()

    @staticmethod
    def kill(p, how=signal.SIGKILL):
        # bwrap's child is the program: die-with-parent takes it along
        p.send_signal(how)
        p.wait()

    def manager(self):
        self.wp = self.start("wireplumber", "-p", "policy", socket=MANAGER)

    def service(self):
        self.said = self.run / f"service{time.monotonic_ns()}"
        self.ear = self.start("/usr/lib/ld-linux-x86-64.so.2", "/tmp/check", socket=MANAGER, stdin=subprocess.PIPE, out=self.said.name)

    def lines(self):
        return [line.split() for line in self.said.read_text().splitlines()]

    def tell(self, what):
        n = sum(w[1] == "done" for w in self.lines())
        self.ear.stdin.write((what + "\n").encode())
        self.ear.stdin.flush()
        wait(lambda: sum(w[1] == "done" for w in self.lines()) > n, "an answer to " + what)
        w = [w for w in self.lines() if w[1] == "done"][-1]
        return dict(p.split("=") for p in w[3:]) | {"at": int(w[0])}

    def why(self, what):
        return int(self.tell(what)["why"])

    def events(self, what):
        return [w for w in self.lines() if w[1] == what]

    def ask(self):  # ready: the hook is there, and what an earlier one left is closed
        wait(lambda: self.why("ask") == 0, "leave to ask")
        n = len(self.events("Ended"))
        wait(lambda: self.tell("state")["hearing"] == "1" or len(self.events("Ended")) > n, "a grant")
        assert self.tell("state")["hearing"] == "1", self.said.read_text()

    def recorder(self, name, *more):
        self.start("pw-record", "--rate", "16000", "--channels", "1", "--format", "s16", "-P", "{ node.name = " + name + " }", *more, "-", out=name)
        wait(lambda: any(self.name(o) == name for o in self.dump()), name)

    def heard(self, name):  # samples that are not silence
        data = (self.run / name).read_bytes()[24:]  # pw-record's own header
        return sum(map(bool, array.array("h", data[: len(data) // 2 * 2])))

    def deaf(self, name, seconds=1.0):
        before = self.heard(name)
        time.sleep(seconds)
        return self.heard(name) == before

    def dump(self):
        return json.loads(self.tool("pw-dump") or "[]")

    @staticmethod
    def name(o):
        return ((o.get("info") or {}).get("props") or {}).get("node.name")

    def linked(self, name, source="rig-mic"):
        all = self.dump()
        ids = {o["id"]: self.name(o) for o in all if o["type"].endswith("Node")}
        return any((ids.get(o["info"]["output-node-id"]), ids.get(o["info"]["input-node-id"])) == (source, name) for o in all if o["type"].endswith("Link"))

    def serial(self, name):
        return next(o["info"]["props"]["object.serial"] for o in self.dump() if self.name(o) == name)

    def up(self):
        self.start("pipewire", socket=MANAGER)
        wait(lambda: any(self.name(o) == "rig-mic" for o in self.dump()), "the graph")
        self.manager()
        self.service()

    def end(self):
        for p in reversed(self.live):
            if p.poll() is None:
                self.kill(p)
        shutil.rmtree(self.run)


def wait(what, name, seconds=12):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if what():
            return
        time.sleep(0.03)
    raise AssertionError("not in time: " + name)


def flows(r, name):
    n = r.heard(name)
    wait(lambda: r.heard(name) > n + 1600, "sound to " + name)


def granted(r):
    """held until granted, by link and by sample; its recorder is not disturbed; released, it is held again"""
    r.recorder("nina-ear")
    assert r.deaf("nina-ear") and r.heard("nina-ear") == 0 and not r.linked("nina-ear")
    r.ask()
    flows(r, "nina-ear")
    assert r.linked("nina-ear")
    r.tell("release")
    wait(lambda: not r.linked("nina-ear"), "the link's end")
    time.sleep(.2)
    assert r.deaf("nina-ear")
    r.ask()
    flows(r, "nina-ear")


def late(r):
    """a recorder that starts after the grant hears"""
    r.ask()
    r.recorder("nina-ear")
    flows(r, "nina-ear")


def others(r):
    """AUD-T23: a program that nobody granted anything hears nothing, by itself, by its own link or by a word of its own"""
    r.recorder("nina-ear")
    r.recorder("page")
    r.ask()
    flows(r, "nina-ear")
    assert not r.linked("page") and r.heard("page") == 0
    text = r.tool("pw-metadata", "-n", "ivx-capture", "0", "permit", f"1 99 {r.serial('page')}", socket=APPLICATION)
    r.tool("pw-metadata", "-n", "ivx-capture", "0", "holds", "1 99", socket=APPLICATION)
    assert r.deaf("page") and r.heard("page") == 0, text
    # A held stream has nothing to link to. One that records the car's own sound has.
    r.recorder("sly", "-P", "{ node.name = sly stream.capture.sink = true }")
    port = lambda: next((line.strip() for line in r.tool("pw-link", "-i").splitlines() if line.startswith("sly:")), None)
    wait(port, "its port")
    n = r.heard("sly")
    r.tool("pw-link", "rig-mic:capture_FL", port(), socket=APPLICATION)
    wait(lambda: "to sly taken away" in r.said.read_text(), "the application's own link and its end", 3)
    time.sleep(.3)
    print(f"     an application's own link gave it {(r.heard('sly') - n) / 16:.0f} ms of sound before it was taken away")
    assert not r.linked("sly") and r.deaf("sly")
    flows(r, "nina-ear")


def monitor(r):
    """who records what the car plays is not touched"""
    r.recorder("car-sound", "-P", "{ node.name = car-sound stream.capture.sink = true }")
    wait(lambda: (r.run / "car-sound").stat().st_size > 32000, "the car's own sound")


def muted(r):
    """AUD-T22: muted, she is deaf at once and stays so until turned to; then the same recorder hears again"""
    r.recorder("nina-ear")
    r.ask()
    flows(r, "nina-ear")
    r.tell("mute on")
    ended = r.events("Ended")[-1]
    assert int(ended[3]) == TAKEN_BY_MUTE
    time.sleep(.15)
    assert r.deaf("nina-ear") and not r.linked("nina-ear") and r.tell("state")["hearing"] == "0"
    assert r.why("ask") == MUTED
    r.tell("mute off")
    assert r.why("ask") == NOT_ACTIVATED and r.deaf("nina-ear", .5)
    assert r.why("tap") == 0
    r.ask()
    flows(r, "nina-ear")


def killed(r):
    """AUD-T26: the service is killed: every microphone is held, and the next one starts from there"""
    r.recorder("nina-ear")
    r.ask()
    flows(r, "nina-ear")
    r.kill(r.ear)
    wait(lambda: not r.linked("nina-ear"), "the link's end", 3)
    time.sleep(.2)
    assert r.deaf("nina-ear")
    r.service()
    wait(lambda: r.tell("state")["device"] == "1", "the device")
    assert r.deaf("nina-ear")
    r.ask()
    flows(r, "nina-ear")


def without(r):
    """the session manager is gone: nothing is granted; it is back: asked again, she hears"""
    r.recorder("nina-ear")
    r.ask()
    flows(r, "nina-ear")
    r.kill(r.wp)
    wait(lambda: r.events("Ended"), "the end")
    assert int(r.events("Ended")[-1][3]) == FAILED and r.why("ask") != 0
    time.sleep(.2)
    assert r.deaf("nina-ear") and not r.linked("nina-ear")
    r.manager()
    r.ask()
    flows(r, "nina-ear")


def unplugged(r):
    """AUD-T21: the microphone is unplugged: said, and nothing else is taken in its place"""
    r.recorder("nina-ear")
    r.ask()
    flows(r, "nina-ear")
    r.tool("pw-cli", "destroy", "rig-mic")
    wait(lambda: r.tell("state")["device"] == "0", "its absence")
    assert r.why("ask") == NO_DEVICE and r.deaf("nina-ear") and r.why("tap") == NO_DEVICE


CASES = [granted, late, others, monitor, muted, killed, without, unplugged]

if __name__ == "__main__":
    bad = 0
    for case in CASES:
        if sys.argv[3:] and case.__name__ not in sys.argv[3:]:
            continue
        rig = Rig(sys.argv[1], sys.argv[2])
        began = time.monotonic()
        try:
            rig.up()
            case(rig)
            print(f"PASS {case.__name__}: {' '.join(case.__doc__.split())} ({time.monotonic() - began:.0f} s)", flush=True)
        except Exception as e:
            bad += 1
            where = e.__traceback__
            while where.tb_next and where.tb_next.tb_frame.f_globals is globals() and where.tb_frame.f_code.co_name != case.__name__:
                where = where.tb_next
            print(f"FAIL {case.__name__} at {where.tb_lineno}: {type(e).__name__} {e}", flush=True)
            if os.environ.get("KEEP"):
                shutil.copytree(rig.run, f"{os.environ['KEEP']}/{case.__name__}", ignore=lambda d, n: [x for x in n if x.startswith("pipewire-0")], dirs_exist_ok=True)
        finally:
            rig.end()
    sys.exit(bad > 0)
