#!/usr/bin/env python3
"""The controls of node_plugin_test (run by hand, not by CI): each entry puts one fault
in and expects the test to fail. The source is restored afterwards. Never two at once
in one checkout. Exit 0 when every one is seen.

    python3 tests/node-plugin/mutate.py [NAME-PART]
"""
import pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parents[2]
RADIO = "plugins/web_radio/apps/WebRadioPlugin/impl/WebRadioPlugin_handlers.cc"
VIEW, MODEL, CORE = "plugins/common/View.h", "ivi-core/NodeModel.cpp", "ivi-core/node/CoreNode.cc"
LOGIC, CHECK = "plugins/web_radio/radio/Radio.cpp", "tests/node-plugin/check.cpp"
COUNTER = "tests/plugins/counter/apps/CounterPlugin/impl/CounterPlugin_handlers.cc"
M = [
 (COUNTER, "a plugin that never attaches", "    s.attach = ", "    if (false) s.attach = "),
 (LOGIC, "the radio's first act does not stop the player", "    player_.stop();\n}\n\nvoid Radio::changed", "}\n\nvoid Radio::changed"),
 (LOGIC, "the wish to play is not told to the audio service", "    audio_.intent(Intent::Playing);\n    changed();\n    return {};", "    changed();\n    return {};"),
 (RADIO, "changes are not told", "{ broadcast_events_radio_state(whole(s)); });\n    // Whoever", "{});\n    // Whoever"),
 (RADIO, "the audio service's decisions are not obeyed", "    s.radio->decided({", "    if (false) s.radio->decided({"),
 (VIEW, "a view does not look for its plugin again", 'if (what == "there" || what == "retry") reach(node);', "if (what == \"retry\") reach(node);"),
 (MODEL, "a new start is never shown", "next.revision <= latest_.revision : !next.read", "next.revision <= latest_.revision : !latest_.start.isEmpty()"),
 (CORE, "attaching is not passed on", "            attached(id, QString::fromUtf8(start));\n", ""),
 (CHECK, "both plugins under one id", 'worker("counter", counter,', 'worker("counter", radio,'),
 (CHECK, "the supervisor does not start it again", '{"restart", "permanent"}', '{"restart", "temporary"}'),
]


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else ""
    bad = run = 0
    for file, name, old, new in M:
        if only not in name:
            continue
        source = root / file
        text = source.read_text()
        if text.count(old) != 1:
            print(f"BAD       {name}: pattern found {text.count(old)} times", flush=True)
            bad += 1
            continue
        run += 1
        try:
            source.write_text(text.replace(old, new))
            p = subprocess.run(["nice", "scripts/bazel", "test", "--lockfile_mode=error", "--jobs=8", "//tests/node-plugin:node_plugin_test"],
                               cwd=root, capture_output=True, text=True)
        finally:
            source.write_text(text)
        said = p.stdout + p.stderr
        if p.returncode == 0 or "FAILED TO BUILD" in said:
            print(f"{'SURVIVED' if p.returncode == 0 else 'NOBUILD '}  {name}", flush=True)
            bad += 1
            continue
        log = (root / "bazel-testlogs/tests/node-plugin/node_plugin_test/test.log").read_text(errors="replace")
        where, passed = re.findall(r"Failed at ([0-9]+)", log), re.findall(r"PASS (NP-\d+)", log)
        print(f"killed    {name}: {'line ' + where[0] if where else 'no line: look at the log'}, after {passed[-1] if passed else 'nothing'}", flush=True)
    print(f"{run} faults put in, {bad} not seen")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
