#!/usr/bin/env python3
"""Mutation check for plugins in Core (run by hand, not by CI).

Each entry reverts one rule by a single textual change and expects its test in
//tests/plugin to fail. The source is restored afterwards. Never two at once in
one checkout (use a worktree). Exit 0 when every mutation is killed.

    python3 ivi-core/mutate.py [NAME-PART]
"""
import pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parent.parent
Y, P, R = "ivi-core/Yaml.cpp", "ivi-core/Plugin.cpp", "ivi-core/Registry.cpp"
M = [
 (Y, "duplicate keys accepted", 'if (map.contains(key)) return fail("duplicate key " + key);', ""),
 (Y, "anchors accepted", 'if (anchor) return fail("an anchor is not allowed");', ""),
 (Y, "tags accepted", 'if (tag) return fail("a tag is not allowed");', ""),
 (Y, "a second document ignored", 'event.type == YAML_STREAM_END_EVENT || fail("a second document")', "true"),
 (P, "unknown keys accepted", "if (!known.contains(key))", "if (false)"),
 (P, "the directory's name not compared", "if (m.name != dir.fileName())", "if (false)"),
 (P, "targets not looked at", '.contains("ivx"))\n', '.contains("ivx") && false)\n'),
 (P, "the old module form accepted", 'if (root.contains("module")) throw', "if (false) throw"),
 (P, "a view without an id", "if (!m.id) throw Refusal(\"view: id is missing", "if (false) throw Refusal(\"view: id is missing"),
 (P, "a library outside the plugin", 'if (!m.library.startsWith(dir.canonicalFilePath() + "/"))', "if (false)"),
 (P, "a missing need accepted", "if (!platform.facilities.contains(need))", "if (false)"),
 (P, "the audio role not compared", "if (s->second.role != role)", "if (false)"),
 (R, "the device not checked at activation", "!missing.isEmpty()) return entry->fail(missing);", "false) return entry->fail(missing);"),
 (R, "the nodes' word on a view not asked", "if (const auto problem = nodes_->problem(plugin); !problem.isEmpty())", "if (QString problem; false)", "plugin"),
 (R, "one QML module for two plugins", "std::any_of(entries_.begin(), entries_.end(), taken)", "false"),
 (P, "an installed plugin takes the image's name", "earlier.contains(dir.fileName())", "false"),
 (P, "installed plugins read on every image", "return device.install ? ", "return true ? "),
 (P, "platform.yaml of another machine", "if (!ofAnyMachine && d.machine != Machine)", "if (false)"),
 (R, "one plugin's process for another's", "processes_.find(entry->plugin->id)", "std::prev(processes_.end())", "plugin_ui"),
]


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else ""
    bad = run = 0
    for path, name, old, new, *by in M:
        if only not in name:
            continue
        source, test = root / path, by[0] if by else "manifest" if path in (Y, P) else "plugin"
        text = source.read_text()
        if text.count(old) != 1:
            print(f"BAD       {name}: pattern found {text.count(old)} times", flush=True)
            bad += 1
            continue
        run += 1
        try:
            source.write_text(text.replace(old, new))
            p = subprocess.run(["nice", "scripts/bazel", "test", "--lockfile_mode=error", "--jobs=8",
                                f"//tests/plugin:{test}_test"], cwd=root, capture_output=True, text=True)
        finally:
            source.write_text(text)
        said = p.stdout + p.stderr
        if p.returncode == 0 or "FAILED TO BUILD" in said or "did NOT complete" in said:
            print(f"{'SURVIVED' if p.returncode == 0 else 'NOBUILD '}  {name}", flush=True)
            bad += 1
            continue
        log = (root / f"bazel-testlogs/tests/plugin/{test}_test/test.log").read_text(errors="replace")
        print(f"killed    {name}: line {', '.join(re.findall(r'Failed at (?:line )?([0-9]+)', log)) or 'none, crashed or timed out'}", flush=True)
    print(f"{run} mutations run, {bad} not killed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
