#!/usr/bin/env python3
"""Mutation check for what the weather plugin does (run by hand, not by CI): each entry takes one rule out and
expects a test to fail with the line that failed. The source is restored afterwards. Never two at once in one checkout.
Exit 0 when every one is killed.

    python3 plugins/weather/forecast/mutate.py [NAME-PART]
"""
import pathlib
import re
import subprocess
import sys

here = pathlib.Path(__file__).resolve().parent
root = here.parents[2]
F, S = "Forecast.cpp", "Source.cpp"
M = [
 (F, "a date that is none", "    if (t.tm_mon != asked.tm_mon || t.tm_mday", "    if (false && t.tm_mday"),
 (F, "steps out of order", " || (!steps.empty() && *at <= steps.back().at)", ""),
 (F, "a temperature that cannot be", '"air_temperature", -90, 60', '"air_temperature", -9e9, 9e9'),
 (F, "a body of any length", "body.size() > kMaxBody", "false"),
 (F, "steps without end", "if (steps.size() == kMaxSteps) break;", ""),
 (F, "six hours taken before one", '{std::pair{"next_1_hours", 1}, std::pair{"next_6_hours", 6}}', '{std::pair{"next_6_hours", 6}, std::pair{"next_1_hours", 1}}'),
 (F, "no wind told as calm", '.wind = number(details, "wind_speed", 0, 150)', '.wind = number(details, "wind_speed", 0, 150).value_or(0)'),
 (F, "thunder told as rain", 'if (has("thunder")) return "thunderstorms";', ""),
 (F, "a forecast holds for ever", "now >= steps[i].at && now < end(steps, i)", "now >= steps[i].at"),
 (F, "the last step holds one hour", "std::max(steps[i].hours, 1) * 3600", "3600"),
 (F, "what is over counts for today", "if (end(steps, i) <= now) continue;\n        // The step", "// The step"),
 (F, "the step that holds counts for yesterday", "local(std::max(step.at, now))", "local(step.at)"),
 (F, "six-hour rain counted as one hour's", "sum.day.rain += step.rain.value_or(0);", "sum.day.rain += step.rain.value_or(0) / std::max(step.hours, 1);"),
 (F, "the day's sky is not the step nearest 13:00", "if (away >= sum.away) continue;", "if (sum.away != 99) continue;"),
 (F, "a six-hour step taken by its start", "(step.hours == 6 ? 3 : 0)", "0"),
 (F, "of equals the later wins", "if (away >= sum.away) continue;", "if (away > sum.away) continue;"),
 (F, "the hour of Greenwich", "const std::tm t = local(at);", "std::tm t{}; const time_t s = at; gmtime_r(&s, &t);"),
 (F, "one day too many", "sums.size() == count", "sums.size() == count + 1"),
 (F, "any trace is rain", "value_or(0) >= 0.1", "value_or(0) > 0"),
 (F, "rain past the hours asked for", "if (steps[i].at >= now + int64_t{hours} * 3600) break;", ""),
 (F, "calm air chills", "t <= 10 && wind > 4.8", "t <= 10"),
 (F, "wind chills a warm day", "t <= 10 && wind > 4.8", "wind > 4.8"),
 (F, "dry heat by a formula for damp", "if (h < 40) return t;", ""),
 (F, "damp heat that cools", "std::max(t, (index - 32) / 1.8)", "(index - 32) / 1.8 - 1"),
 (F, "the graph begins in the past", "while (first < steps.size() && end(steps, first) <= now) ++first;", ""),
 (F, "low clouds are all clouds", '"cloud_area_fraction_low"', '"cloud_area_fraction"'),
 (F, "the chance is not read", 'step.chance = number(', 'if (false) step.chance = number('),
 (S, "a place that is none", "if (area && !valid(*area)) return;", ""),
 ("Source.h", "two requests at once", "return !asking_ && now >= next_;", "return now >= next_;"),
 ("Source.h", "before it expires", "return !asking_ && now >= next_;", "return !asking_;"),
 (S, "an answer to another question", "if (number != number_ || !asking_) return;", "if (!asking_) return;"),
 (S, "an answer nobody waits for", "if (number != number_ || !asking_) return;", "if (number != number_) return;"),
 (S, "it waits for ever", "if (asking_ && now - asked_ >= kTimeout)", "if (false)"),
 (S, "not changed, of a forecast that is too old", "answer.status == 304 && kept(now) && of_ == asking_", "answer.status == 304"),
 (S, "a refusal tried again in a minute", "std::to_string(answer.status), kLeast, now", "std::to_string(answer.status), 0, now"),
 (S, "every failure waits a minute", "retry_ = std::min(retry_ * 2, kLeast);", ""),
 (S, "waits for hours", "retry_ = std::min(retry_ * 2, kLeast);", "retry_ = retry_ * 2;"),
 (S, "a failure long ago still counts", "    why_.clear();\n    retry_ = kFirstRetry;\n    unanswered_ = 0;\n    next_ = now + std::clamp", "    why_.clear();\n    unanswered_ = 0;\n    next_ = now + std::clamp"),
 (S, "a silence long ago still counts", "    retry_ = kFirstRetry;\n    unanswered_ = 0;\n    next_ = now + std::clamp", "    retry_ = kFirstRetry;\n    next_ = now + std::clamp"),
 (S, "any date in Expires", "std::clamp(freshFor(answer.date, answer.expires), kLeast, kMost)", "std::max(freshFor(answer.date, answer.expires), kLeast)"),
 (S, "asked too often", "std::clamp(freshFor(answer.date, answer.expires), kLeast, kMost)", "std::min(freshFor(answer.date, answer.expires), kMost)"),
 (S, "every crossing asks anew", "<= 1 && across <= 1", "<= 0 && across <= 0"),
 (S, "the forecast of far away", "if (held && !near(*held, *area)) forget(now);", ""),
 (S, "asked with the place of before", "    area_ = area;\n", "    if (area) area_ = area;\n"),
 (S, "the date line", "across = std::min(across, 3600 - across);", ""),
 (S, "a tunnel forgets the forecast", "if (!area) return;", "if (!area) return forget(now);"),
 (S, "the place beside asked as unchanged", "if (kept(now) && of_ == area_)", "if (kept(now))"),
 (S, "minus lost under one degree", '(tenths < 0 ? "-" : "") + std::to_string(whole / 10)', "std::to_string(tenths / 10)"),
 (S, "a no from the service told as silence", ", kLeast, now, Service::Refuses)", ", kLeast, now)"),
 (S, "a service that is well again is not", "    service_ = Service::Well;\n", ""),
 ("Source.h", "an old forecast shown for ever", "!steps_.empty() && now - confirmed_ < kKept", "!steps_.empty()"),
 # a service that did not answer: asked again soon, and at once when the network changes (common/net/Backoff.h)
 (S, "no answer waits as an error", "    if (!answered) {", "    if (false) {"),
 (S, "a change of the network not taken", "    if (unanswered_ && !asking_) next_ = std::min(next_, now);", ""),
 (S, "a change of the network asks one that answered", "    if (unanswered_ && !asking_)", "    if (!asking_)"),
]
part = sys.argv[1] if len(sys.argv) > 1 else ""
left = 0
for name, what, old, new in M:
    if part not in what:
        continue
    path = here / name
    text = path.read_text()
    if text.count(old) != 1:
        sys.exit(f"{what}: {text.count(old)} times in {name}")
    try:
        path.write_text(text.replace(old, new))
        run = subprocess.run(["scripts/bazel", "test", "--jobs=8", "--test_output=errors", "@weather//forecast:all"],
                             cwd=root, capture_output=True, text=True)
    finally:
        path.write_text(text)
    line = re.search(r"Failed at \d+: .*", run.stdout + run.stderr)
    left += line is None
    print(f"{'killed' if line else 'NONE  '} {what}: {line and line[0]}", flush=True)
print(f"{left} left")
sys.exit(1 if left else 0)
