#!/usr/bin/env python3
"""Mutation check for //audio:policy_test (run by hand, not by CI).

Each entry reverts one rule of audio/Policy.cpp by a single textual change, runs
`scripts/bazel test //audio:policy_test`, and expects the test to fail. The
source is restored afterwards. Exit 0 when every mutation is killed.

    python3 audio/mutate.py            # all, against //audio:policy_test
    python3 audio/mutate.py fight      # only names containing "fight"
    python3 audio/mutate.py --ui       # the System UI wiring (system-ui/AudioHost.cpp)
                                       # against //tests/system-ui:audio_ui_test
    python3 audio/mutate.py --pw       # the PipeWire backend (audio/PipeWire.cpp)
                                       # against //audio:pipewire_test
    python3 audio/mutate.py --check    # aud-graph-check's meter and verdict (audio/GraphCheck.h)
                                       # against //audio:graph_check_test
    python3 audio/mutate.py --mute     # which nodes carry a call's mute (audio/CallMute.h)
                                       # against //audio:call_mute_test
    python3 audio/mutate.py --backoff  # how soon PipeWire is tried again (audio/Backoff.h)
                                       # against //audio:call_mute_test
"""
import pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parent.parent
UI = "--ui" in sys.argv
PW = "--pw" in sys.argv
GC = "--check" in sys.argv
MU = "--mute" in sys.argv
BO = "--backoff" in sys.argv
if BO:
    src, target = root / "audio/Backoff.h", "//audio:call_mute_test"
    log, test = root / "bazel-testlogs/audio/call_mute_test/test.log", root / "audio/call_mute_test.cpp"
elif MU:
    src, target = root / "audio/CallMute.h", "//audio:call_mute_test"
    log, test = root / "bazel-testlogs/audio/call_mute_test/test.log", root / "audio/call_mute_test.cpp"
elif GC:
    src, target = root / "audio/GraphCheck.h", "//audio:graph_check_test"
    log, test = root / "bazel-testlogs/audio/graph_check_test/test.log", root / "audio/graph_check_test.cpp"
elif PW:
    src, target = root / "audio/PipeWire.cpp", "//audio:pipewire_test"
    log, test = root / "bazel-testlogs/audio/pipewire_test/test.log", root / "audio/pipewire_test.cpp"
else:
    src = root / ("system-ui/AudioHost.cpp" if UI else "audio/Policy.cpp")
    target = "//tests/system-ui:audio_ui_test" if UI else "//audio:policy_test"
    log = root / ("bazel-testlogs/tests/system-ui/audio_ui_test/test.log" if UI else "bazel-testlogs/audio/policy_test/test.log")
    test = root / ("tests/system-ui/audio.cpp" if UI else "audio/policy_test.cpp")

M = [
 ("a raised own volume not reported", "n.stream && n.info.own > 1 + Eps", "false"),
 ("an unbound stream's own volume reported", "n.stream && n.info.own > 1 + Eps", "n.info.own > 1 + Eps"),
 ("an unmute sent before a duck", "quieter(key, p) != first", "first"),
 ("grant before confirmation", "    if (!othersReady(l)) return false;\n    const auto own", "    const auto own"),
 ("own stream unmuted before the others are confirmed", "mute = l->state == LeaseState::Pending && !othersReady(*l);", "mute = false;"),
 ("duck readiness against the last desired value", "same(p->second.confirmed, config_.trim(s.role) * duck(s));", "(!p->second.desired || same(p->second.confirmed, *p->second.desired));"),
 ("relative steps from the confirmed value", "    if (base_) {\n        current = *base_;  // where AUD is taking it", "    if (false) {\n        current = *base_;  // where AUD is taking it"),
 ("a client's word for its role is taken (AUD-T14)", "    return add(client, name, role->second, {});", "    return add(client, name, config_.rule(name, name) ? name : role->second, {});"),
 ("ducks stack multiplicatively", "g = std::min(g, gain);", "g = g * gain;"),
 ("a service's stream known by any unit", "if (s.unit != n.info.unit) continue;", ""),
 ("a service for any caller", "|| !s->second.clients.count(client.app)", ""),
 ("two clients for one service", "        if (other.unit == s->second.unit && (other.name == service || other.owner.app != client.app)) {", "        if (false) {"),
 ("one role of a part registered twice", "(other.name == service || other.owner.app != client.app)", "other.owner.app != client.app"),
 ("another client takes a role of a unit spoken for", "(other.name == service || other.owner.app != client.app)", "other.name == service"),
 ("a part's role takes a stream whatever it names", "            if (!s.mediaRole.empty() && s.mediaRole != n.info.mediaRole) continue;\n", ""),
 ("an undeclared role not said", "    if (!several) return std::nullopt;\n    return stream.mediaRole;", "    return std::nullopt;"),
 ("a unit's only part beside parts told apart", "(!of.empty() && (of.count(\"\") || s.mediaRole.empty())) || ", ""),
 ("two parts of one media.role", " || !of.insert(s.mediaRole).second", " || (of.insert(s.mediaRole), false)"),
 ("the call ducks no music", '{"call", "media", Action::Duck, 0.15}', '{"call", "media", Action::Mix, 1.0}'),
 ("the call ducks no prompt", '{"call", "navigation", Action::Duck, 0.4}', '{"call", "navigation", Action::Mix, 1.0}'),
 ("a prompt ducks the call", '{"navigation", "call", Action::Mix, 1.0}', '{"navigation", "call", Action::Duck, 0.25}'),
 ("a call talked over by Nina", '{"call", "nina_tts", Action::Pause, 1.0}', '{"call", "nina_tts", Action::Mix, 1.0}'),
 ("two calls at once", '{"call", "call", Action::Deny, 1.0}', '{"call", "call", Action::Mix, 1.0}'),
 ("a tone ducks music", '{"system", "media", Action::Mix, 1.0}', '{"system", "media", Action::Duck, 0.5}'),
 ("a tone ducks the call", '{"system", "call", Action::Mix, 1.0}', '{"system", "call", Action::Duck, 0.5}'),
 ("the player's next stream not taken", "    if (bound)  // a player", "    if (false)  // a player"),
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
 ("binding ignores pid", "        if (s.owner.pid != n.info.pid) continue;\n", ""),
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

# The wiring of AUD into the System UI host (AUD-EXP-P01..P06).
M_UI = [
 ("no snapshot when L8 connects", "    ++sent_;\n    experience_->audio(o);\n}\n\nvoid AudioHost::observe", "}\n\nvoid AudioHost::observe"),
 ("observations not sent to L8", "    if (!experience_) return;\n    const auto o = observation(full);", "    return;\n    const auto o = observation(full);"),
 ("activity context not forwarded", "    context();\n}", "}"),
 ("applied binding ignored", "policy().setUserVolume(binding_, policy().epoch(), gain);", "policy().setUserVolume(policy().binding(), policy().epoch(), gain);"),
 ("volume steps from the confirmed value", "policy().stepUserVolume(binding_, policy().epoch(), steps);", "policy().setUserVolume(binding_, policy().epoch(), baseGain() + 0.05 * steps);"),
 ("audible without confirmed focus", "o.streams.push_back({v.app, v.role, active && !v.muted && v.effectiveGain > 0, v.effectiveGain});", "o.streams.push_back({v.app, v.role, !v.muted && v.effectiveGain > 0, v.effectiveGain});"),
]

# The PipeWire backend (PW-01..PW-12).
M_PW = [
    ("whose user a stream is, forgotten", "s.uid = peer->second.uid;", "s.uid = 0;"),
 ("the client's own volume not reported", "post([e, serial, own](BackendEvents& ev) { ev.ownVolume(e, serial, own); });", ""),
 ("a device's sink muted without softMute", "if (n->sink() && n->device) {", "if (false) {"),
 ("softMute on a sink that is no device's", "if (n->sink() && n->device) {", "if (n->sink()) {"),
 ("own commands taken for another writer", "auto it = pending.find({key, p});", "auto it = pending.end();"),
 ("a no-op waits for an event that never comes", "if (!pending.count(key) && known && same(current, value)) {", "if (false) {"),
 ("commands for an earlier epoch applied", "if (c.epoch != epoch || !core || !ready) {", "if (!core || !ready) {"),
 ("sink values reported as stream values", "changed(n, n.sink() ? Property::MasterGain : Property::StreamGain, f);", "changed(n, Property::StreamGain, f);"),
 ("pid as the client claims it", "clientPid[id] = number(spa_dict_lookup(props, PW_KEY_SEC_PID));", "clientPid[id] = number(spa_dict_lookup(props, PW_KEY_APP_PROCESS_ID));"),
 ("snapshot without the master", "            if (const Node* m = bySerial(master)) {", "            if (const Node* m = nullptr) {"),
 ("another writer's change not reported", "        post([e, v](BackendEvents& ev) { ev.observed(e, v); });", ""),
 ("a stream's end not reported", "            if (n->announced && ready) post([e, serial](BackendEvents& ev) { ev.gone(e, serial); });", ""),
 ("no reconnection after a lost daemon", "                if (!self->core) self->connect();", ""),
 ("the graph's plumbing taken for streams", "n.internal = spa_dict_lookup(p, PW_KEY_NODE_LINK_GROUP) != nullptr;", "n.internal = false;"),
 ("a plumbing sink chosen as the master", "            if (n->internal) continue;\n", ""),
 ("an AUD write confirmed without the node's read-back", "        pending[key] = {request, value, seq};", "        (void)seq;\n        post([e, request, value](BackendEvents& ev) { ev.applied(e, request, value); });"),
 ("plumbing changes not reported", "        if (n.internal && plumbing) {", "        if (false) {"),
 ("a new stream told before the hook's mute", "return n.stream() && birthMs > 0 && !marked.count(n.serial);", "return false;"),
 ("a stream without the hook's mute never told", "                    self->announce(*n);\n", ""),
 ("the hook's mark does not end the wait", "if (n && n->unmarkedUntil != std::chrono::steady_clock::time_point{}) announce(*n);", ""),
 ("a stream without the mark not reported", "if (self->unmarked)", "if (false)"),
 ("a mute taken for the mark", "!marked.count(n.serial); }", "!marked.count(n.serial) && !n.mute; }"),
 ("any key taken for the mark", 'std::strcmp(key, "muted") == 0', "true"),
 ("an unmarked stream in the snapshot", "if (n->stream() && n->announced) snap", "if (n->stream()) snap"),
 ("the marks' loss not reported", "            reportMarks(false);\n", ""),
 ("the marks' return not reported", "if (marks && marksLost) reportMarks(true);", ""),
 ("the first marks reported as a return", "if (marks && marksLost)", "if (marks)"),
 ("every node reported as plumbing", "        if (n.internal && plumbing) {", "        if (plumbing) {"),
 ("a call's route said done with no card", "if (cards.empty()) return CallCard::Outcome::NoCard;", ""),
 ("a call's microphone not watched", "if (kind != CallMicrophones::Kind::None) return bindMic(id, props);", ""),
 ("a mark not set on a call's node", "        setMutes(callMics.mark(serial));  // a call's microphone", "        callMics.mark(serial);  // a call's microphone"),
 ("an unmarked call node not said", "if (self->unmarkedCall) self->post(", "if (false) self->post("),
 ("a marked call node said as unmarked", "if (self->callMics.marked(id)) {\n                        m.unmarkedUntil = {};", "if (false) {\n                        m.unmarkedUntil = {};"),
 ("an unmarked call node said again", "                        m.unmarkedUntil = {};\n                        if (self->unmarkedCall)", "                        m.unmarkedUntil = std::chrono::steady_clock::now();\n                        if (self->unmarkedCall)"),
 ("a refused connection tried every 500 ms", "            scheduleRetry(backoff.next());\n            return;", "            scheduleRetry(500);\n            return;"),
 ("a lost connection tried again after 500 ms", "self->scheduleRetry(self->backoff.next());", "self->scheduleRetry(500);"),
 ("the back-off never from 50 ms again", "            backoff.reset();\n", ""),
 ("a graph not known taken as known", "!impl_->ready ? CallMute::Presence::Unknown", "false ? CallMute::Presence::Unknown"),
 ("call's microphones always there", "impl_->callMics.any() ? CallMute::Presence::Some", "true ? CallMute::Presence::Some"),
]

# Which nodes carry a call's mute (CallMute.h).
M_MUTE = [
 ("the canceller's source not known by name", "        if (name == CancellerSource) return Kind::Canceller;\n", ""),
 ("a playback taken for the call's microphone", "        if (mediaClass != CaptureClass) return Kind::None;\n", ""),
 ("any recording taken for the call's", "if (name.rfind(\"bluez_output.\", 0) == 0 || role == \"Call\") return Kind::Stream;\n        return Kind::None;", "return Kind::Stream;"),
 ("born heard", "    bool muted_ = true;", "    bool muted_ = false;"),
 ("an unmarked node set", "        if (!marked) return {};\n", ""),
 ("a mark before its node forgotten", "const bool marked = marks_.count(serial) > 0;", "const bool marked = false;"),
 ("a new mark for a known node not set again", "                n.marked = true;\n                out.emplace_back(id, muted_);", "                if (!n.marked) out.emplace_back(id, muted_);\n                n.marked = true;"),
 ("unmarked nodes set with the rest", "            if (n.marked) out.emplace_back(id, muted_);", "            out.emplace_back(id, muted_);"),
 ("the old daemon's marks kept", "        nodes_.clear();\n        marks_.clear();\n", "        nodes_.clear();\n"),
 ("the state forgotten with the graph", "        marks_.clear();\n    }", "        marks_.clear();\n        muted_ = true;\n    }"),
 ("the state's change not sent", "        muted_ = on;\n        return all();", "        muted_ = on;\n        return {};"),
]

# How soon PipeWire is tried again (Backoff.h).
M_BACKOFF = [
 ("the first try at 500 ms", "    long delay_ = First;", "    long delay_ = Most;"),
 ("no doubling", "std::min(delay_ * 2, Most)", "std::min(delay_ + First, Most)"),
 ("no bound", "std::min(delay_ * 2, Most)", "delay_ * 2"),
 ("never from 50 ms again", "    void reset() { delay_ = First; }", "    void reset() {}"),
]

# aud-graph-check's own judgement.
M_GC = [
 ("any earlier write explains a change", "asked.erase(asked.begin(), asked.begin() + long(i) + 1);", ""),
 ("the hook excuses a mute at any time", "if (first && value > 0.5)", "if (p == Property::StreamMute && value > 0.5)"),
 ("the hook's mute taken for a writer", "if (first && value > 0.5)", "if (false)"),
 ("a gain taken for the hook's", "p == Property::StreamMute && muted_", "muted_"),
 ("an outside unmute taken for the hook's", "if (first && value > 0.5)", "if (first)"),
 ("a block of 20 ms", "BlockFrames = Rate / 20;", "BlockFrames = Rate / 50;"),
 ("role loopbacks' volume not judged", "std::fabs(n.volume - 1.0) > 1e-3 || n.muted;", "n.muted;"),
 ("role loopbacks' mute not judged", "std::fabs(n.volume - 1.0) > 1e-3 || n.muted;", "std::fabs(n.volume - 1.0) > 1e-3;"),
 ("no loopback seen passes", "if (!seen() && !noneExpected)", "if (false)"),
 ("only the playback side watched", ' || name.rfind("input.loopback.sink.role.", 0) == 0;', ";"),
 ("other plumbing taken for a role loopback", "        if (!is(n.name)) return {};\n", ""),
]


def groups(lines):
    if PW:  # the check (PW-nn) whose PASS line follows each failing line
        text = test.read_text().split("\n")
        found = set()
        for n in lines:
            for i in range(n - 1, len(text)):
                m = re.search(r"PASS (PW-\d+)", text[i])
                if m:
                    found.add(m.group(1))
                    break
        return sorted(found)
    if MU or BO:  # the functions of call_mute_test.cpp
        starts = [(i + 1, m.group(1)) for i, l in enumerate(test.read_text().split("\n")) if (m := re.match(r"^void (\w+)\(\) \{", l))]
        return sorted({max((s for s in starts if s[0] <= n), default=(0, "?"))[1] for n in lines})
    if UI:  # the scenario (AUD-EXP-Pnn) each failing line belongs to
        text = test.read_text().split("\n")
        found = set()
        for n in lines:
            for i in range(n - 1, -1, -1):
                m = re.search(r"// ---- (AUD-EXP-P\d+)", text[i])
                if m:
                    found.add(m.group(1))
                    break
        return sorted(found)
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
    args = [a for a in sys.argv[1:] if a not in ("--ui", "--pw", "--check", "--mute", "--backoff")]
    only = args[0] if args else ""
    orig = src.read_text()
    survivors = run = 0
    try:
        for name, old, new in (M_BACKOFF if BO else M_MUTE if MU else M_GC if GC else M_PW if PW else M_UI if UI else M):
            if only and only not in name:
                continue
            if orig.count(old) != 1:
                print(f"BAD       {name}: pattern found {orig.count(old)} times")
                survivors += 1
                continue
            run += 1
            src.write_text(orig.replace(old, new))
            p = subprocess.run(["nice", "scripts/bazel", "test", "--lockfile_mode=error", "--jobs=12",
                                target], cwd=root, capture_output=True, text=True)
            if p.returncode == 0:
                print(f"SURVIVED  {name}")
                survivors += 1
                continue
            if "FAILED TO BUILD" in p.stdout + p.stderr:
                print(f"NOBUILD   {name}")
                survivors += 1
                continue
            text = log.read_text(errors="replace")
            failed = [int(x) for x in re.findall(r"Failed at (\d+)", text)]
            if not failed and PW:
                print(f"killed    {name}: crashed or timed out ({(p.stdout + p.stderr).count('TIMEOUT')} timeouts)")
                continue
            print(f"killed    {name}: {', '.join(groups(failed))}")
    finally:
        src.write_text(orig)
    print(f"{run} mutations run, {survivors} survived")
    return 1 if survivors else 0


if __name__ == "__main__":
    sys.exit(main())
