#!/usr/bin/env python3
"""Mutation check for the web radio's view (run by hand, not by CI).

Each entry reverts one rule by a single textual change and expects
//tests/web-radio to fail. The source is restored afterwards. Never two at once in
one checkout. Exit 0 when every one is killed.

    python3 plugins/web_radio/qml/mutate.py [NAME-PART]
"""
import pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parents[3]
R, C, P = ("plugins/web_radio/qml/" + f for f in ("Radio.qml", "Controls.qml", "Panel.qml"))
T, N, UI = "system-ui/qml/TopBar.qml", "ivi-core/NodeModel.cpp", "web-radio:web_radio_ui"
L, F = ("ivi-core/catalog/" + f for f in ("List.qml", "Frame.qml"))
M = [
 (R, UI, "an answer of before taken for the new call's", "            if (mine !== calls) return\n", ""),
 (R, UI, "a paused station not active", '"playing", "paused"].includes', '"playing"].includes'),
 (C, UI, "a second call while one is pending", 'radio.available && radio.pending === ""', "radio.available"),
 (R, UI, "a refusal without its reason", 'said(answer.problem, "") || ', ""),
 (R, UI, "no answer taken for done", "if (came && answer.done) return", "if (!came || answer.done) return"),
 (R, UI, "a refusal hidden while it plays", 'refusal || (active ? "" : said(now.problem, now.about))', 'active ? "" : refusal || said(now.problem, now.about)'),
 (R, UI, "a refusal that stays", "forget.restart()", ""),
 (R, UI, "a refusal over the next state", '        refusal = ""  // the state', "        // the state"),
 (F, UI, "an old state shown as true", "text: frame.here ? frame.content.line", "text: true ? frame.content.line"),
 (P, UI, "a failure shown as a stop", "text: panel.radio.problem", 'text: ""'),
 (R, UI, "a problem without its own words", 'turnRanOut: qsTr("The radio\'s turn ran out."),', ""),
 (R, UI, "the last station forgotten", "if (station) last = station", ""),
 (R, UI, "the list read once", "onListedChanged: read()", ""),
 (R, UI, "an unknown state taken for a stop", '})[what] ?? ""', '})[what] ?? qsTr("Stopped")'),
 (C, UI, "controls that work with nobody there", 'radio.available && radio.pending === ""', 'radio.pending === ""'),
 (C, UI, "the button always plays", "controls.radio.active ? controls.radio.stop()", "false ? controls.radio.stop()"),
 (L, UI, "the station that plays can be chosen", " && !on\n", "\n"),
 (T, UI, "a failed plugin not said in the launcher", 'model.state === "Failed"', "false"),
 # what every view of a node is given
 (N, UI, "an older state shown", "next.revision <= latest_.revision : ", "false : "),
 (N, UI, "a start shown before it has attached", "if (!attached_.isEmpty() && latest_.start == attached_)", "if (true)"),
 (N, UI, "the last word of a start that is gone", "next.revision <= latest_.revision : !next.read", "next.revision <= latest_.revision : false"),
 (N, UI, "a call waited for without end", "    w.bound->start(Bound);\n", ""),
]


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else ""
    bad = run = 0
    for path, test, name, old, new in M:
        if only not in name:
            continue
        source = root / path
        text = source.read_text()
        if text.count(old) != 1:
            print(f"BAD       {name}: pattern found {text.count(old)} times", flush=True)
            bad += 1
            continue
        run += 1
        try:
            source.write_text(text.replace(old, new))
            p = subprocess.run(["nice", "scripts/bazel", "test", "--lockfile_mode=error", "--jobs=8",
                                f"//tests/{test}_test"], cwd=root, capture_output=True, text=True)
        finally:
            source.write_text(text)
        said = p.stdout + p.stderr
        if p.returncode == 0 or "FAILED TO BUILD" in said or "did NOT complete" in said:
            print(f"{'SURVIVED' if p.returncode == 0 else 'NOBUILD '}  {name}", flush=True)
            bad += 1
            continue
        log = (root / f"bazel-testlogs/tests/{test.replace(':', '/')}_test/test.log").read_text(errors="replace")
        print(f"killed    {name}: line {', '.join(re.findall(r'Failed at (?:line )?([0-9]+)', log)) or 'NONE: look at the log, it may be a crash of the test itself'}", flush=True)
    print(f"{run} mutations run, {bad} not killed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
