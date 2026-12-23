#!/usr/bin/env python3
"""Try the plugin whole, in a network of its own: a supervisor with the plugin's process, and
@pero_theia's node_host, which was built without it, loading and unloading its view.

    bazel build //apps/... @pero_theia//platform/runtime:node_host \\
                @pero_theia//platform/supervisor/main:supervisor
    python3 test/try_plugin.py
"""
import json, os, re, shutil, signal, subprocess, sys, tempfile, time
from pathlib import Path

WS = Path(__file__).resolve().parents[1]
BIN = WS / "bazel-bin"
FWK = BIN / "external" / "pero_theia+" / "platform"
ART = (WS / "system/web_radio/package.art").read_text()
VIEW_TYPE, ID = (int(x, 0) for x in re.search(
    r"node atomic WebRadioView [{]\s*tipc type=(\w+) instance=(\w+)", ART).groups())

if os.environ.get("TRY_PLUGIN_NET") != "own":
    os.environ["TRY_PLUGIN_NET"] = "own"
    os.execvp("unshare", ["unshare", "-Urn", sys.executable, *sys.argv])

tmp = Path(tempfile.mkdtemp(prefix="try-web_radio."))
(tmp / "executor.json").write_text(json.dumps(dict(
    name="root", machine="m", strategy="one_for_one", max_restarts=3, max_seconds=5,
    children=[dict(name="apps", strategy="one_for_one", max_restarts=3, max_seconds=5, children=[
        dict(name="web_radio", type="worker", restart="permanent", shutdown=1000,
             start_cmd=[str(BIN / "apps/WebRadioPlugin/main/web_radio")])])])))
env = {k: v for k, v in os.environ.items() if not k.startswith("THEIA_")}
env.update(THEIA_SUPERVISOR_MANIFEST=str(tmp / "executor.json"), THEIA_INSTALL_DIR=str(tmp),
           THEIA_ROOT_DIR=str(tmp))
sup_log, host_log = tmp / "supervisor.log", tmp / "host.log"
sup = subprocess.Popen([str(FWK / "supervisor/main/supervisor")], env=env, cwd=tmp,
                       stdout=open(sup_log, "w"), stderr=subprocess.STDOUT)
host = subprocess.Popen([str(FWK / "runtime/node_host")], env=env, cwd=tmp, text=True, bufsize=1,
                        stdin=subprocess.PIPE, stdout=open(host_log, "w"), stderr=subprocess.STDOUT)


def expect(log, pattern, what, since=0, wait=10.0):
    end = time.time() + wait
    while time.time() < end:
        m = re.search(pattern, log.read_text(errors="replace")[since:])
        if m:
            print("ok   -", what + ":", m.group(0))
            return m
        time.sleep(0.05)
    sys.exit(f"FAIL - {what}: no /{pattern}/ in {log}\n" + log.read_text(errors="replace")[-3000:])


def published():
    out = subprocess.run(["tipc", "nametable", "show"], capture_output=True, text=True).stdout
    return sum(l.split()[:2] == [str(VIEW_TYPE), str(ID)] for l in out.splitlines())


try:
    expect(sup_log, r"web_radio_plugin.*up", "the plugin's process runs")
    for turn in (1, 2):
        at, sat = len(host_log.read_text()), len(sup_log.read_text())
        print(f"load {BIN / 'apps/WebRadioView/library/libWebRadioView.so'} {ID}", file=host.stdin)
        expect(host_log, rf"(?m)^loaded {ID}$", f"turn {turn}: loaded", at)
        expect(host_log, r"event \d+; the plugin says: sent \d+, listeners 1", "an event, and a call answered", at)
        assert published() == 1
        time.sleep(4)                                     # longer than the supervisor's patience
        at, sat = len(host_log.read_text()), len(sup_log.read_text())
        print(f"unload {ID}", file=host.stdin)
        expect(host_log, rf"(?m)^unloaded {ID} in \d+ ms$", "unloaded", at)
        expect(sup_log, r"listeners: 0", "the plugin sees it leave", sat)
        assert published() == 0, "the view's address is still there"
        lib = "libWebRadioView.so"
        assert lib not in Path(f"/proc/{host.pid}/maps").read_text(), f"{lib} is still in the process"
        at = len(host_log.read_text())
        time.sleep(4)
        assert host.poll() is None and "event" not in host_log.read_text()[at:]
        print("ok   - nothing of it is left, the process runs on")
    host.stdin.close()
    assert host.wait(5) == 0
    sup.send_signal(signal.SIGTERM)
    assert sup.wait(10) == 0
    shutil.rmtree(tmp)
    print("PASS")
finally:
    for p in (host, sup):
        if p.poll() is None: p.kill()
