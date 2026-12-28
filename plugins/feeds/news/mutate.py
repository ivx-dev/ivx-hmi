#!/usr/bin/env python3
"""Puts faults into the news and into plugins/common/net, one at a time: each must make a test fail. By hand, not in CI;
never two at once in one checkout. The source is restored afterwards.

    python3 plugins/feeds/news/mutate.py [PART-OF-A-NAME]
"""
import pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parents[3]
NEWS, FETCH, STORY = "plugins/feeds/news/News.cpp", "plugins/feeds/news/Fetch.cpp", "plugins/feeds/news/Story.cpp"
GET, NODE = "plugins/common/net/Get.cpp", "plugins/feeds/apps/FeedsPlugin/impl/FeedsPlugin_handlers.cc"
PANEL = "plugins/feeds/qml/Panel.qml"
CARD = "plugins/feeds/qml/News.qml"  # not NEWS: that is News.cpp
BACKOFF, WATCH = "plugins/common/net/Backoff.h", "plugins/common/net/NetWatch.cpp"
M = [
 (CARD, "the card's story without its publisher", "arg(stories[0].publisher)", 'arg("")'),
 (PANEL, "the summary is not there", "panel.story.summary || ", ""),
 (PANEL, "no way back to the list", 'onPressed: panel.chosen = ""', "onPressed: {}"),
 (GET, "a redirect leads anywhere", "if (!allowed(url)) {", "if (!hop && !allowed(url)) {"),
 (GET, "any port of a host", '!port.empty()) host += ":" + port;', "false) host += port;"),
 (GET, "a name and password in the address", " || !part(u.get(), CURLUPART_USER).empty()", ""),
 (GET, "an answer of any length", "if (body.size() + n > Get::MaxBody) return 0;", ""),
 (GET, "the end waits for the server", "    if (multi_) curl_multi_wakeup(multi_);\n", ""),
 (GET, "the last question's headers stay", "        Answer a;\n        if (!allowed", "        static Answer a;\n        if (!allowed"),
 (FETCH, "everything is read anew each time", 'headers["If-None-Match"] = known->second;', ";"),
 (FETCH, "a server that is busy has said no", "a.status == 408 || a.status >= 500 ? Fetched::Unreachable : Fetched::Refused", "Fetched::Refused"),
 (NEWS, "a publisher more than plugin.yaml has", '{"npr", "NPR", "https://feeds.npr.org', '{"npr", "NPR", "https://other.npr.org'),
 (NEWS, "a failure is tried again at once", "f.due = ms_() + f.wait;", "f.due = ms_();"),
 (NEWS, "old stories stay for ever", "minutes(s) * 60 <= Kept && ", ""),
 (NEWS, "stories outlive their publisher's silence", "now - f.good > Held", "now - f.good > 100 * Held"),
 (NEWS, "one that is switched off is asked", "if (!f.source.on || f.asked", "if (f.asked"),
 (NEWS, "an answer from before the choice is taken", "if (std::exchange(f.stale, false)) return;", ""),
 (NEWS, "given up, and then 'not changed'", "fetch_(i, f.stories.empty());", "fetch_(i, false);"),
 (NODE, "the choice is forgotten at a start", "    s.news->choose(chosen(s));\n    // Who", "    // Who"),
 (NEWS, "one publisher fills the page", "if (asked.each && wanted.size() == 1 && taken[i.publisher] >= asked.each) continue;", ""),
 (NEWS, "a date in the future is on top", " || s.published > now + Ahead", ""),
 (NEWS, "a publisher that is not there has no news", "if (!known) return std::nullopt;", ""),
 (NODE, "a change is not told to the view", "            broadcast_events_feeds_page(page(s));\n            if", "            if"),
 (NODE, "nothing new is told when nobody can be reached", "case Phase::Offline: return FEEDS_OFFLINE;", "case Phase::Offline: return FEEDS_LOADING;"),
 # a server that is not reached: asked again soon, and at once when the network changes (common/net/Backoff.h, NetWatch.h)
 (NEWS, "no answer waits as an error", "} else if (what.what == Fetched::Unreachable) {", "} else if (false) {"),
 (NEWS, "a change of the network not taken", "if (f.unreached && !f.asked) f.due = std::min(f.due, ms_());", ";"),
 (NEWS, "a change of the network asks one that answered", "if (f.unreached && !f.asked)", "if (!f.asked)"),
 (BACKOFF, "no doubling", "d *= 2;", "d *= 1;"),
 (BACKOFF, "no ceiling", "std::min(d, RetryMost)", "d"),
 (BACKOFF, "no jitter", "* retryJitter())", ")"),
 (WATCH, "a refused socket not said", "    if (fd_ < 0) {\n        error_ = errno;\n        return;", "    if (fd_ < 0) {\n        return;"),
 (WATCH, "a reason said while it watches", "    if (fd_ >= 0) return {};\n", ""),
 (WATCH, "a change never seen", "            any = true;\n            continue;\n        }\n        if (n < 0 && errno == EINTR)", "            continue;\n        }\n        if (n < 0 && errno == EINTR)"),
]
TESTS = ["@feeds//...", "//plugins/common:net_test", "//plugins/common:netwatch_test", "//tests/node-plugin:feeds_own_test"]
part = sys.argv[1] if len(sys.argv) > 1 else ""
left = 0
for name, what, old, new in M:
    if part not in what:
        continue
    path = root / name
    text = path.read_text()
    if text.count(old) != 1:
        sys.exit(f"{what}: {text.count(old)} times in {name}")
    try:
        path.write_text(text.replace(old, new))
        run = subprocess.run(["scripts/bazel", "test", "--jobs=8", "--keep_going", "--test_output=errors", *TESTS],
                             cwd=root, capture_output=True, text=True)
    finally:
        path.write_text(text)
    out = run.stdout + run.stderr
    line = re.search(r"^(Failed at \d+ .*|\S+\.cpp:\d+: .*|TIMEOUT.*)", out, re.M)
    if run.returncode == 1 or (run.returncode and not line):
        sys.exit(f"{what}: it does not build\n{out[-1500:]}")
    left += line is None
    print(f"{'killed' if line else 'NONE  '} {what}: {line and line[0][:150]}", flush=True)
print(f"{left} left")
sys.exit(1 if left else 0)
