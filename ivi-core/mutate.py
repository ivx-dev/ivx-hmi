#!/usr/bin/env python3
"""Mutation check for plugins in Core (run by hand, not by CI).

Each entry reverts one rule by a single textual change and expects its test in
//tests/plugin to fail. The source is restored afterwards. Never two at once in
one checkout (use a worktree). Exit 0 when every mutation is killed.

    python3 ivi-core/mutate.py [NAME-PART]
"""
import pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parent.parent
Y, P, L, R = "ivi-core/Yaml.cpp", "ivi-core/Plugin.cpp", "ivi-core/PluginModel.cpp", "ivi-core/Registry.cpp"
C = "system-ui/qml/PluginsCard.qml"
M = [
 (Y, "duplicate keys accepted", 'if (map.contains(key)) return fail("duplicate key " + key);', ""),
 (Y, "anchors accepted", 'if (anchor) return fail("an anchor is not allowed");', ""),
 (Y, "tags accepted", 'if (tag) return fail("a tag is not allowed");', ""),
 (Y, "a second document ignored", 'event.type == YAML_STREAM_END_EVENT || fail("a second document")', "true"),
 (P, "unknown keys accepted", "if (!known.contains(key))", "if (false)"),
 (P, "the directory's name not compared", "if (m.name != dir.fileName())", "if (false)"),
 (P, "targets not looked at", '.contains("ivx"))\n', '.contains("ivx") && false)\n'),
 (P, "view.ui not compared with module.routes", "if (!served.contains(route)) throw", "if (false) throw"),
 (P, "a library outside the plugin", 'if (!m.library.startsWith(dir.canonicalFilePath() + "/"))', "if (false)"),
 (P, "a missing need accepted", "if (!platform.facilities.contains(need))", "if (false)"),
 (P, "no standard for call_ms", '.toObject().value("call_ms")', '.toObject()["call_ms"]'),
 (P, "the audio role not compared", "if (s->second.role != role)", "if (false)"),
 (R, "the device not checked at activation", "!missing.isEmpty()) return entry->fail(missing);", "false) return entry->fail(missing);"),
 (P, "another plugin's library accepted", 'metadata["MetaData"].toObject()["plugin"] != plugin.name', "false", "plugin"),
 (P, "another view interface accepted", 'metadata["IID"] != IVX_VIEW_IID', "false", "plugin"),
 (R, "one QML module for two plugins", "std::any_of(entries_.begin(), entries_.end(), taken)", "false"),
 (L, "the state read before the events are open", "if (status(events_) == 200 && !reading_) snapshot();\n    });", "});\n    snapshot();"),
 (L, "a gap applied", "if (revision(next) > revision(state_) + 1) return snapshot();", ""),
 (L, "an old event applied", "if (revision(next) <= revision(state_)) return;", ""),
 (L, "another start not noticed", "if (start(next) != start(state_)) return snapshot();", ""),
 (L, "a bare state taken for an event", 'told["data"].toObject()', "told"),
 (L, "a restart not noticed", "        if (!reading_) return snapshot();\n", ""),
 (L, "a restart during the reading lost", "        passed_.emplace();\n", ""),
 (L, "an event during the reading lost", "        passed_ = next;\n", ""),
 (L, "undeclared routes sent", "&& routes_.contains(route)", ""),
 (L, "no bound on calls under way", "calls_ < 8", "true"),
 (L, "no bound on a call's time", "QTimer::singleShot(callMs_ + 500, reply, &QNetworkReply::abort);", ""),
 (L, "no bound on an answer's size", "if (reply->bytesAvailable() > MaxBody) reply->abort();", ""),
 (L, "no bound on an event's size", "if (line_.size() + data_.size() > MaxBody) return lost();", ""),
 (L, "a silent host not noticed", "    handshake_.start(Handshake);\n    connect(events_", "    connect(events_"),
 (P, "an installed plugin takes the image's name", "earlier.contains(dir.fileName())", "false"),
 (P, "installed plugins read on every image", "return device.install ? ", "return true ? "),
 (P, "platform.yaml of another machine", "if (d.machine != Machine)", "if (false)"),
 (L, "a call cut off when the events end", "if (!calls_) network_.clearConnectionCache();", "network_.clearConnectionCache();"),
 (L, "failed connections kept", "    if (!calls_) network_.clearConnectionCache();\n", ""),
 (L, "no reconnection", "    retry_.start(backoff_);\n", ""),
 (C, "the plugin's own word before the supervisor's", 'text: one.process.stopped ? qsTr("stopped") : ', 'text: ', "plugin_ui"),
 (C, "Start again on every plugin", "visible: one.process.stopped\n", "visible: true\n", "plugin_ui"),
 (C, "Start again does nothing", "onPressed: frame.features.restart(one.featureId)", "", "plugin_ui"),
 (C, "too much memory is not said", 'one.process.overMemory ? qsTr(", the', 'false ? qsTr(", the', "plugin_ui"),
 (R, "one plugin's process for another's", "processes_.find(entry->plugin->id)", "std::prev(processes_.end())", "plugin_ui"),
 (L, "the state dropped with the host", '    link_ = "away";\n', '    link_ = "away";\n    state_ = {};\n'),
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
