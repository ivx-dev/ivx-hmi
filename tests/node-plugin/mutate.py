#!/usr/bin/env python3
"""The controls of this folder's tests and, with `nina`, of scripts/with-nina web_radio (run by hand,
not by CI): each entry puts one fault in and expects the test to fail. The source is restored afterwards. Never two at once
in one checkout. Exit 0 when every one is seen.

    python3 tests/node-plugin/mutate.py [nina] [NAME-PART]
"""
import pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parents[2]
RADIO = "plugins/web_radio/apps/WebRadioPlugin/impl/WebRadioPlugin_handlers.cc"
VIEW, MODEL, CORE = "plugins/common/View.h", "ivi-core/NodeModel.cpp", "ivi-core/node/CoreNode.cc"
LOGIC, CHECK, PROCESSES = "plugins/web_radio/radio/Radio.cpp", "tests/node-plugin/Rig.h", "tests/node-plugin/Processes.h"
KEPT = "plugins/common/Kept.cc"
FEEDS = "plugins/feeds/apps/FeedsPlugin/impl/FeedsPlugin_handlers.cc"
WATCH = "ivi-core/node/SupervisorWatch.cc"
SETTINGS, SETTINGS_VIEW = "plugins/common/Settings.h", "plugins/common/SettingsView.h"
SYSTEM, HERS, OWN, PAGE, DATA, PAGE_LOOK = (f"plugins/settings/web/{name}" for name in ("system.js", "hers.js", "plugins.js", "page.js", "data.js", "settings.html"))
COUNTER = "tests/plugins/counter/apps/CounterPlugin/impl/CounterPlugin_handlers.cc"
M = [
 (COUNTER, "a plugin that never attaches", "    s.attach = ", "    if (false) s.attach = "),
 (LOGIC, "the radio's first act does not stop the player", "    player_.stop();\n}\n\nvoid Radio::changed", "}\n\nvoid Radio::changed"),
 (LOGIC, "the wish to play is not told to the audio service", "    audio_.intent(Intent::Playing);\n    changed();\n    return {};", "    changed();\n    return {};"),
 (RADIO, "changes are not told", "        broadcast_events_radio_state(whole(s));\n        if", "        if"),
 (RADIO, "the audio service's decisions are not obeyed", "    s.radio->decided({", "    if (false) s.radio->decided({"),
 (RADIO, "it does not play again after a crash", "            s.radio->play(s.kept->before());\n", ""),
 (RADIO, "a stop is not remembered", "now.wanted ? now.station : std::string()", "now.wanted ? now.station : std::string(\"drone-zone\")"),
 (KEPT, "what plays is not written down", "return unproven_ || write(now_);", "return true;"),
 (KEPT, "an orderly end is taken for a crash", "Kept::~Kept() { write({}); }", "Kept::~Kept() {}"),
 (SETTINGS, "a setting out of its limits is taken", "if (!wrong_.empty()) return Set::Wrong;", ""),
 (SETTINGS, "a setting is not kept", "if (!file_.write(lines)) return Set::NotKept;", ""),
 (SETTINGS, "one setting's bad value is not set back", "        settings::reset(value, kind);\n            if (was", "        if (was"),
 (SYSTEM, "the software: a step not known is said as up to date", "unknown: at => [`Software ${at.runs || \"unknown\"}`", "unknown: at => [`Software ${at.runs || \"unknown\"}, up to date`"),
 (SYSTEM, "the software: valid false is not heeded", "if (at.valid === false) return", "if (false) return"),
 (SYSTEM, "the software: not asked again while a step is under way", "if (UnderWay.includes(software.at?.step) && !document.hidden) next", "if (false) next"),
 (SYSTEM, "the software: the button stays on while a step is under way", "off(going || park || software.busy)", "off(park || software.busy)"),
 (SYSTEM, "the software: another release is asked for", "{do: \"install\", release: at.offered}", "{do: \"install\", release: \"\"}"),
 (SYSTEM, "the software: not parked is not heeded", "at.step === \"offered\" && at.parked === false", "false"),
 (SYSTEM, "the software: UCM's reason is not shown", "answer.error || (answer.accepted ? \"\" : answer.reason || \"it was not taken\")", "\"\""),
 (SYSTEM, "the software: UCM's silence is not said", "sentence(at.error || \"the update service does not answer\")", "\"\""),
 (HERS, "the settings: a control is there though she does not take its action", "data.can(\"greet\") ? toggle", "true ? toggle"),
 (HERS, "the settings: a quiet time has no day", "if (!days.length) return", "if (false) return"),
 (HERS, "the settings: who is waited for is not said", "(waits ? `<div", "(false ? `<div"),
 (HERS, "the settings: a person's picture is not shown", "${picture(large(one))}", ""),
 (OWN, "the settings: a plugin is removed at the first press", "ui.sure === one.name ? button", "true ? button"),
 (OWN, "the settings: a switched off plugin is asked for as on", "one.name, one.off)} ${off(", "one.name, !one.off)} ${off("),
 (PAGE, "the settings: the Marketplace does not ask for its list by itself", "listed !== one.id) freshen()", "listed !== one.id) {}"),
 (DATA, "the settings: opened again soon, the Marketplace shows an older answer", "        await look(true)\n", ""),
 (DATA, "the settings: another address waits its three minutes", "address() === of || ", "true || "),
 (PAGE, "the settings: the dial stays at the end of a subject", "    if (next) open(next.id)\n", ""),
 (PAGE, "the settings: what is typed is taken by what comes meanwhile", "if (held || field()) return", "if (held) return"),
 (PAGE, "the settings: the field stays under the keys", "    card.dataset.typing = \"\"\n", ""),
 (PAGE_LOOK, "the settings: upright, a list flows sideways", "@media (max-aspect-ratio: 1) {", "@media (max-aspect-ratio: 0) {"),
 (OWN, "the settings: a plugin's title is not its name", "one.title || called", "called"),
 (OWN, "the settings: a switch that is under way is seen as before", "?? !one.off  ", "&& !one.off  "),
 (PAGE_LOOK, "the settings: small letters", "1.8rem/2.2rem \"Roboto Flex\"", "1.6rem/2.2rem \"Roboto Flex\""),
 (PAGE_LOOK, "the settings: a small target", ".btn { height: 4.8rem;", ".btn { height: 4rem;"),
 (PAGE_LOOK, "the settings: not larger on a larger screen", "clamp(1px, min(100vh / 418, 100vw / 455), 2px)", "1px"),
 (SETTINGS_VIEW, "what a panel does not name is set too", "    m.settings = now.reply.settings;\n", ""),
 (COUNTER, "a new setting is not told to the panels", "        ++s.revision;  // so", "        // so"),
 ("plugins/web_radio/plugin.yaml", "a folder is forgotten in plugin.yaml", "  folders: [run] ", "  folders: [] "),
 (VIEW, "a view does not look for its plugin again", 'if (what == "there" || what == "retry") reach(node);', "if (what == \"retry\") reach(node);"),
 (MODEL, "a new start is never shown", "next.revision <= latest_.revision : !next.read", "next.revision <= latest_.revision : !latest_.start.isEmpty()"),
 (CORE, "attaching is not passed on", "            attached(id, QString::fromUtf8(start), QString::fromUtf8(nina));\n", ""),
 (WATCH, "the supervisor's word: the last failure is not counted", "row.restart_count + 1", "row.restart_count"),
 (WATCH, "the supervisor's word: a plugin given up is not stopped", "p.stopped = row.state == 0;", ""),
 (WATCH, "the supervisor's word: every plugin's is the first one's", "return uint32_t(std::strtoul(end + 1, nullptr, 0));", "return 1;"),
 (WATCH, "the supervisor's word: a change is not told", "    if (now == last_) return;\n", "    if (now.size() == last_.size()) return;\n"),
 (WATCH, "the supervisor's word: starting again is not asked for", "        wanted_.insert(id);\n", ""),
 (FEEDS, "the news' stamp: no word on its service", "    m.stamp.link = serviceOf(s.news->phase());", "    // "),
 (FEEDS, "the news' stamp: none chosen is never set up", "case Phase::NoneOn: return PLUGIN_LINK_UNKNOWN;", "case Phase::NoneOn: return PLUGIN_LINK_UNSET;"),
 (FEEDS, "the news' stamp: none reachable is well", "return PLUGIN_LINK_UNREACHABLE;", "return PLUGIN_LINK_WELL;"),
 (FEEDS, "the news' stamp: still reading is a fault", "case Phase::Loading: return PLUGIN_LINK_UNKNOWN;", "case Phase::Loading: return PLUGIN_LINK_UNREACHABLE;"),
 (CHECK, "every plugin's entry starts the first one's process", "{p.program}, env", "{plugins[0].program}, env"),
 (CHECK, "a plugin's process is left the machine's system bus", ',\n                            {"DBUS_SYSTEM_BUS_ADDRESS", systemBus}}', '}'),
 (PROCESSES, "the supervisor does not start it again", '{"restart", "permanent"}', '{"restart", "temporary"}'),
]
ATTACH = "plugins/common/Attach.cc"
NINA = [
 (RADIO, "a wrong name is answered without the stations", "if (a.problem == Problem::NoSuchStation) list(m, *s.radio);", ""),
 (RADIO, "Nina is not told that the state changed", "if (s.nina) s.nina->changed(now.revision);", ""),
 (RADIO, "the messages are another build's", "ivx::plugin::Model}", '"0000000000000000"}'),
 (ATTACH, "it attaches to her once and never again", "present_ = due_ = e.present;", "present_ = e.present, due_ = e.present && !nina_;"),
 ("plugins/web_radio/nina/readings.yaml", "the rules take a quiet radio for one that plays", "[quiet]", "[sounding]"),
 (PROCESSES, "the supervisor does not start it again", '{"restart", "permanent"}', '{"restart", "temporary"}'),
]


def main():
    words = sys.argv[1:]
    nina = words[:1] == ["nina"]
    only = "".join(words[nina:])
    test = ["scripts/with-nina", "web_radio"] if nina else ["scripts/bazel", "test", "--lockfile_mode=error", "--jobs=8", "//tests/node-plugin/..."]
    bad = run = 0
    for file, name, old, new in NINA if nina else M:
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
            p = subprocess.run(["nice", *test], cwd=root, capture_output=True, text=True, errors="replace")
        finally:
            source.write_text(text)
        said = p.stdout + p.stderr
        if p.returncode == 0 or "FAILED TO BUILD" in said or "did NOT complete" in said:
            print(f"{'SURVIVED' if p.returncode == 0 else 'NOBUILD '}  {name}", flush=True)
            bad += 1
            continue
        failed = re.findall(r"^//tests/node-plugin:(\w+) +(?:FAILED|TIMEOUT)", said, re.M)
        seen = []
        for one in [None] if nina else failed:
            log = (root / f"bazel-testlogs/tests/node-plugin/{one}/test.log").read_text(errors="replace") if one else said
            where, passed = re.findall(r"Failed at ([0-9]+)", log), re.findall(r"PASS (\w\w-\d+)", log)
            seen.append(f"{one or 'with Nina'} at {'line ' + where[0] if where else 'no line: look at the log'}, after {passed[-1] if passed else 'nothing'}")
        print(f"killed    {name}: {'; '.join(seen) or 'NO TEST FAILED: look at it'}", flush=True)
    print(f"{run} faults put in, {bad} not seen")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
