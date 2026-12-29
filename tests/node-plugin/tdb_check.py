#!/usr/bin/env python3
"""tdb, Theia's debug bridge, reads the radio's calls and events by name (run by hand:
it needs a checkout of Theia at the pin of MODULE.bazel, and in Python its Artheia,
prompt_toolkit and grpcio-tools).

    unshare -Urn python3 tests/node-plugin/tdb_check.py THEIA SUPERVISOR LOG RADIO CORE_HOST RADIO_VIEW

Theia has no trace point where a node sends to a group, so the event is read where it
arrives: at the view, in IVI Core. There is no audio service here, so the radio's answer to a press is that it had none.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile, time

theia, supervisor, log, radio, core_host, view = (os.path.abspath(a) for a in sys.argv[1:7])
here = pathlib.Path(__file__).resolve().parents[2]
tmp = pathlib.Path(tempfile.mkdtemp(prefix="ivx-tdb."))
proto = [here / "plugins/web_radio/proto", here / "plugins/common/proto"]
env = dict(os.environ, THEIA_ROOT=theia, PYTHONUNBUFFERED="1", THEIA_PROTO_PATH=":".join(map(str, proto)))
started = []


def start(args, name, **kw):
    out = open(tmp / name, "w")
    p = subprocess.Popen(args, stdout=out, stderr=subprocess.STDOUT, text=True, **kw)
    started.append(p)
    return p


def tdb(*args):
    return [sys.executable, theia + "/tools/tdb/tdb.py", *args]


def wait(true, seconds, what):
    end = time.time() + seconds
    while not true():
        if time.time() > end:
            sys.exit(f"FAIL {what}; logs in {tmp}")
        time.sleep(0.1)


def up(process, name, says, what):  # its start is no measurement: the limit is only for what never comes
    end = time.time() + 60
    while says not in text(name):
        ended = process.poll()
        if says in text(name):
            return
        if ended is not None or time.time() > end:
            how = "not up after 60 s, still running" if ended is None else f"it ended with {ended}"
            sys.exit(f"FAIL no {what}: {how}; its last output:\n{text(name)[-2000:]}\nlogs in {tmp}")
        time.sleep(0.1)


def worker(name, program, nodes, **env):
    return dict(name=name, type="worker", restart="permanent", shutdown=1000, start_cmd=[program], env=env,
                nodes=[dict(name=n, reporting=True, tipc_type=t, tipc_instance=i) for n, t, i in nodes])


def text(name):
    return (tmp / name).read_text()


try:
    tree = [worker("log", log, [("log_daemon", "0x80010003", "0"), ("log_pump", "0x80010023", "0"), ("trace_pump", "0x80010013", "0")]),
            worker("web_radio", radio, [("web_radio_plugin", "0xd0495301", "1")], IVX_MPD_SOCKET=str(tmp / "mpd"))]
    (tmp / "executor.json").write_text(json.dumps(dict(name="root", machine="m", strategy="one_for_one", max_restarts=5, max_seconds=5, children=[
        dict(name="app", strategy="one_for_one", max_restarts=5, max_seconds=5, children=tree)])))
    root = start([supervisor], "supervisor", env=dict(env, THEIA_SUPERVISOR_MANIFEST=str(tmp / "executor.json"), THEIA_INSTALL_DIR=str(tmp), THEIA_ROOT_DIR=str(tmp)))
    up(root, "supervisor", "[#web_radio_plugin] up", "radio")
    version = next(line.split()[1] for line in (here / "plugins/web_radio/plugin.yaml").read_text().splitlines() if line.startswith("version:"))
    place = tmp / "plugins/web-radio/view/x86_64" / version
    place.mkdir(parents=True)
    (tmp / "services").mkdir()
    shutil.copy(view, place / "libWebRadioView.so")  # a link out of the plugin is refused
    (tmp / "plugins/web-radio/plugin.yaml").write_text((here / "plugins/web_radio/plugin.yaml").read_text().replace(", audio-focus/1", "").split("system:")[0]
                                                       + "view:" + (here / "plugins/web_radio/plugin.yaml").read_text().split("view:")[-1])
    core = start([core_host, str(tmp / "plugins"), str(tmp / "services")], "core", stdin=subprocess.PIPE, env=dict(env, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software", THEIA_TRACE="1"))
    up(core, "core", "listening", "IVI Core")
    start(tdb("tracecat"), "records", env=env)
    for kind in ("CAST_IN", "CALL_OUT"):  # what comes in, with its content, and the answers
        said = subprocess.run(tdb("trace", "web_radio_plugin", kind), env=env, capture_output=True, text=True, timeout=40)
        print((said.stdout + said.stderr).strip())
    time.sleep(3)  # tracecat parses the model, then joins
    print(subprocess.run(tdb("ps"), env=env, capture_output=True, text=True, timeout=40).stdout)
    for line in ("show web-radio full", "press web-radio web-radio.play"):
        core.stdin.write(line + "\n")
        core.stdin.flush()
        time.sleep(1.5)
    wait(lambda: "RadioPlay" in text("records") and "RadioState" in text("records"), 8, "not read by name: " + text("records")[:1500])
    for line in text("records").splitlines():
        print(line[:420])
    print("PASS")
finally:
    for p in reversed(started):
        p.terminate()
    for p in started:
        p.wait(10)
