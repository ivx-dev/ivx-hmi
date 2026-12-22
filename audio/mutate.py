#!/usr/bin/env python3
"""Mutation check for //audio:policy_test (run by hand, not by CI).

Each entry reverts one rule of audio/Policy.cpp by a single textual change, runs
`scripts/bazel test //audio:policy_test`, and expects the test to fail. The
source is restored afterwards. Exit 0 when every mutation is killed.

    python3 audio/mutate.py            # all
    python3 audio/mutate.py fight      # only names containing "fight"
"""
import pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parent.parent
src = root / "audio/Policy.cpp"
log = root / "bazel-testlogs/audio/policy_test/test.log"
test = root / "audio/policy_test.cpp"

M = [
 ("grant before confirmation", "    if (reconciling_ || blocked(l)) return false;\n    const auto own", "    return true;\n    const auto own"),
 ("ducks stack multiplicatively", "g = std::min(g, gain);", "g = g * gain;"),
 ("ended leases keep ducking", "if (m.stream == s.id || !(admitted(m.state) || m.held)) continue;", "if (m.stream == s.id) continue;"),
 ("no confirmation bound", "if (!p.request || now <= p.deadline) continue;", "if (true) continue;"),
 ("no pending-lease bound", "} else if (l.state == LeaseState::Pending && now > l.deadline) {", "} else if (false) {"),
 ("backend failure not revoking", "    dirty_ = true;\n    lost(key.first, Reason::BackendFailed);", "    dirty_ = true;"),
 ("owner death not revoking", "if (l.pid == pid && live(l.state)) end(l, LeaseState::Revoked, Reason::OwnerGone);", ""),
 ("release not idempotent", "if (live(l.state)) end(l, LeaseState::Released, Reason::Released);", "end(l, LeaseState::Released, Reason::Released);"),
 ("cross-client release allowed", "    if (l.pid != client.pid) return Reason::NotOwner;\n", ""),
 ("stale epoch accepted", "    if (epoch != epoch_) r.reason = Reason::StaleEpoch;\n    else if", "    if"),
 ("stale lease token accepted", "    if (l.token != token) return Reason::StaleToken;\n", ""),
 ("queue unbounded", "if (delayed_.size() >= config_.queueLimit) {", "if (false) {"),
 ("no client-did-not-pause mute", "mute = now >= l->pauseDeadline;", "mute = false;"),
 ("restart does not suspend", "        bool hold = reconciling_;\n", "        bool hold = false;\n"),
 ("old-epoch events accepted", "    if (epoch == backendEpoch_ && epoch) return true;", "    return true;"),
 ("restart drops held ducks", "!(admitted(m.state) || m.held)", "!admitted(m.state)"),
 ("unbound streams audible", "if (config_.unbound == UnboundPolicy::Mute) want[{node, Property::StreamMute}] = 1;", ""),
 ("binding ignores pid", "if (s.node || s.owner.pid != n.info.pid) continue;", "if (s.node) continue;"),
 ("stale binding accepted", "    if (binding != binding_) return Reason::StaleBinding;\n    if (!(gain", "    if (!(gain"),
 ("source change resumes", "    if (intent == Intent::Stopped || intent == Intent::SourceChanged)\n        if (Lease* l", "    if (false)\n        if (Lease* l"),
 ("manual pause undone", "l->restored && playing);", "l->restored);"),
 ("new source plays under a pause", " || action(b, l.role) == Action::Pause;", ";"),
 ("no supersede", "    if (Lease* old = leaseOf(stream)) end(*old, LeaseState::Revoked, Reason::Superseded);\n", ""),
 ("transient renewable", "    if (l.mode != FocusMode::Gain) return Reason::Denied;  // transient leases have a bounded life\n", ""),
 ("GAIN_TRANSIENT may duck", "if (r->action == Action::Duck && by.mode == FocusMode::GainTransient) return Action::Pause;", ""),
 ("registered streams audible without a lease", "bool mute = config_.muteWithoutLease;", "bool mute = false;"),
 ("delayed requests never expire", "        if (now >= l.expiry) {", "        if (l.state != LeaseState::Delayed && now >= l.expiry) {"),
 ("replace spares suspended", "if (a == Action::Replace) end(b, LeaseState::Revoked, Reason::Preempted);", "if (a == Action::Replace && b.state != LeaseState::Suspended) end(b, LeaseState::Revoked, Reason::Preempted);"),
 ("fight window ignored", "(p.outside && now - *p.outside <= config_.fightWindow)", "p.outside.has_value()"),
 ("degraded at the first outside change", "const bool fight = p.degraded || (p.outside && now - *p.outside <= config_.fightWindow);", "const bool fight = true;"),
 ("degraded never retried", "if (p.degraded && p.outside && now - *p.outside >= config_.retryQuiet) {", "if (false) {"),
 ("retry forgets the fight", "            p.outside = now;  // an outside change right after this write is a fight again\n", ""),
 ("degraded denies every request", "    bool delay = false;\n    for (const auto& [id, b] : leases_) {", "    if (degraded()) { *why = Reason::BackendDegraded; return Admission::Deny; }\n    bool delay = false;\n    for (const auto& [id, b] : leases_) {"),
 ("older binding revision installed", "if (binding.revision < binding_.revision || (binding.revision == binding_.revision && binding.id != binding_.id))", "if (false)"),
 ("control ignores the binding revision", "    if (binding != binding_) return Reason::StaleBinding;\n    if (!(gain", "    if (binding.id != binding_.id) return Reason::StaleBinding;\n    if (!(gain"),
 ("local control not preapproved", "      binding_(config_.localControl) {}", "      binding_() {}"),
 ("tokens derived from epoch and count", "    s.token = hex(entropy_.next()) + hex(entropy_.next());", "    s.token = hex(epoch_ << 32 | s.id) + hex(0);"),
]


def groups(lines):
    """The test groups (functions in policy_test.cpp) that contain the failing lines."""
    starts = [(i + 1, m.group(1)) for i, l in enumerate(test.read_text().split("\n"))
              if (m := re.match(r"^int (\w+)\(\) \{", l))]
    found = set()
    for n in lines:
        name = None
        for at, fn in starts:
            if at <= n:
                name = fn
        found.add(name)
    return sorted(f for f in found if f)


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else ""
    orig = src.read_text()
    survivors = run = 0
    try:
        for name, old, new in M:
            if only and only not in name:
                continue
            if orig.count(old) != 1:
                print(f"BAD       {name}: pattern found {orig.count(old)} times")
                survivors += 1
                continue
            run += 1
            src.write_text(orig.replace(old, new))
            p = subprocess.run(["nice", "scripts/bazel", "test", "--lockfile_mode=error", "--jobs=12",
                                "//audio:policy_test"], cwd=root, capture_output=True, text=True)
            if p.returncode == 0:
                print(f"SURVIVED  {name}")
                survivors += 1
                continue
            if "FAILED TO BUILD" in p.stdout + p.stderr:
                print(f"NOBUILD   {name}")
                survivors += 1
                continue
            failed = [int(x) for x in re.findall(r"Failed at (\d+)", log.read_text(errors="replace"))]
            print(f"killed    {name}: {', '.join(groups(failed))}")
    finally:
        src.write_text(orig)
    print(f"{run} mutations run, {survivors} survived")
    return 1 if survivors else 0


if __name__ == "__main__":
    sys.exit(main())
