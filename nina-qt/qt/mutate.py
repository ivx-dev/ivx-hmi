#!/usr/bin/env python3
"""Mutation check for Nina Qt's day and night (run by hand, not by CI): contract 4 (ivxcontrol.h) and PageHost's car
mode (doorlook.h). Each entry reverts one rule by a single textual change and expects its test to fail. The source is
restored afterwards. Never two at once in one checkout. Exit 0 when every mutation is killed.

    NINA_QT_BUILD=<a configured CMake build of nina-qt/qt> python3 mutate.py [NAME-PART]
"""
import os, pathlib, subprocess, sys

here = pathlib.Path(__file__).resolve().parent
build = pathlib.Path(os.environ["NINA_QT_BUILD"])
C, D = here / "src/ivxcontrol.cpp", here / "src/doorlook.cpp"
FOUR, DOOR = "tst_ivxnopos", "tst_doorlook"
M = [
 (C, FOUR, "look said before speaks 4", 'if (four_) print("look " + choice);', 'print("look " + choice);'),
 (C, FOUR, "daynight said before speaks 4", 'if (four_) print("daynight " + mode);', 'print("daynight " + mode);'),
 (C, FOUR, "the look kept is not said at 4", 'if (!look_.isEmpty()) print("look " + look_);', ''),
 (C, FOUR, "a daynight said before one is heard", 'if (!daynight_.isEmpty()) print("daynight " + daynight_);', 'print("daynight " + daynight_);'),
 (C, FOUR, "a look that is no word of theirs said", 'if (!words.contains(choice) || choice == look_) return;', 'if (choice == look_) return;'),
 (C, FOUR, "the same daynight said again", '|| mode == daynight_) return;', ') return;'),
 (D, DOOR, "other kinds taken", 'if (e.value("ev").toString() != "appearance") return;', ''),
 (D, DOOR, "events of another name taken", 'if (name != "ev") return;', ''),
 (D, DOOR, "a choice that is no word of theirs taken", '(c == "auto" || c == "light" || c == "dark") && ', ''),
 (D, DOOR, "the same choice told again", '&& c != choice_) {', ') {'),
 (D, DOOR, "the look lost when the stream ends", '        again_.start(wait_);', '        choice_.clear();\n        again_.start(wait_);'),
 (D, DOOR, "the state not asked again at a new connection", '  link_.call(Path, State,', '  static bool once = false;\n  if (std::exchange(once, true)) return;\n  link_.call(Path, State,'),
 (D, DOOR, "another call made of the door", 'link_.call(Path, State,', 'link_.call(Path, R"({"do":"set","choice":"dark"})",'),
 (D, DOOR, "the wait not doubled", 'wait_ = qMin(wait_ * 2, MostMs);', ''),
 (D, DOOR, "the wait without bound", 'qMin(wait_ * 2, MostMs)', 'wait_ * 2'),
 (D, DOOR, "the wait not shortened when the state comes", '    wait_ = FirstMs;\n    take(body);\n  });', '    take(body);\n  });'),
]

def run(test):
    r = subprocess.run(["ninja", "-C", str(build), "-j4", test], capture_output=True, text=True)
    if r.returncode != 0:
        return False, r.stdout[-2000:]
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software")
    r = subprocess.run([str(build / test)], capture_output=True, text=True, env=env, timeout=120)
    return r.returncode == 0, r.stdout[-2000:]

want = sys.argv[1] if len(sys.argv) > 1 else ""
missed = 0
for path, test, name, old, new in M:
    if want not in name:
        continue
    src = path.read_text()
    assert src.count(old) == 1, f"{name}: the place is not found once in {path.name}"
    try:
        path.write_text(src.replace(old, new))
        ok, _ = run(test)
    finally:
        path.write_text(src)
    missed += ok
    print(f"{'MISSED' if ok else 'KILLED'} {name}", flush=True)
ok = all(run(t)[0] for t in (FOUR, DOOR))
print("restored, the tests pass" if ok else "RESTORED SOURCE FAILS")
sys.exit(1 if missed or not ok else 0)
