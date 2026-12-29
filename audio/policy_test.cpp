// IVX-AUD step 2: the playback-focus policy core against the simulated backend,
// with a fake clock. Acceptance scenarios AUD-T01 to T07, T12 to T15 and T33
// (IVX-AUD §16), the §7 example, and the enforcement rules of §5/§8 and the
// step-1 review (bounds, second writer, backend restart, binding, unbound streams).
#include "Policy.h"
#include "Simulated.h"
#include "Unit.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); return 1; } } while (0)

using namespace ivx::audio;

namespace {

struct FakeClock : Clock {
    Millis t = 1000;
    Millis now() const override { return t; }
};

struct SeqEntropy : Entropy {  // deterministic, but not derived from epoch or ids
    uint64_t state;
    explicit SeqEntropy(uint64_t seed = 0x1234) : state(seed) {}
    uint64_t next() override {
        uint64_t x = (state += 0x9e3779b97f4a7c15ull);
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
        return x ^ (x >> 31);
    }
};

const Binding Master = Config().localControl;

struct App {
    ClientId id;
    Registered reg;
    uint64_t node = 0;
};

bool near(double a, double b) { return std::fabs(a - b) < 5e-5; }  // four decimals

Config mixing() {  // §7's example has Nina and navigation sounding together
    Config c = Config::reference();
    for (auto& r : c.rules)
        if ((r.incoming == "navigation" && r.existing == "nina_tts") ||
            (r.incoming == "nina_tts" && r.existing == "navigation"))
            r.action = Action::Mix;
    return c;
}

struct Rig {
    FakeClock clock;
    SimulatedBackend sim;
    SeqEntropy entropy;
    Policy aud;
    std::vector<FocusEvent> events;
    Snapshot snap;

    explicit Rig(Config c = Config::reference(), double master = 0.65, uint64_t epoch = 7)
        : aud(std::move(c), sim, clock, entropy, epoch) {
        sim.preset(MasterNode, Property::MasterGain, master);
        sim.attach(aud);
        aud.connect([this](const FocusEvent& e) { events.push_back(e); }, [this](const Snapshot& s) { snap = s; });
        sim.start();
        settle();
    }
    void settle() {
        while (sim.pump()) {}
        aud.tick();
    }
    void advance(Millis ms) {
        clock.t += ms;
        aud.tick();
    }
    App app(uint64_t pid, const std::string& name, bool node = true, std::string token = "-") {
        App a;
        a.id = {pid, name};
        a.reg = aud.registerStream(a.id, name);
        if (node)
            a.node = sim.addStream({0, pid, name, "Music", token == "-" ? a.reg.token : token, true, 1.0, false});
        settle();
        return a;
    }
    Response ask(const App& a, FocusMode m, Millis d = 0) {
        return aud.request(a.id, a.reg.stream, a.reg.token, aud.epoch(), m, d);
    }
    Reason drop(const App& a, const Response& r) { return aud.release(a.id, r.lease, r.token, aud.epoch()); }
    const StreamView* view(const App& a) const {
        for (const auto& s : snap.streams)
            if (s.stream == a.reg.stream) return &s;
        return nullptr;
    }
    double eff(const App& a) const { return view(a) ? view(a)->effectiveGain : -1; }
    size_t count(LeaseId l, Notice n) const {
        size_t k = 0;
        for (const auto& e : events) k += e.lease == l && e.notice == n;
        return k;
    }
    const FocusEvent* last(LeaseId l) const {
        for (auto it = events.rbegin(); it != events.rend(); ++it)
            if (it->lease == l) return &*it;
        return nullptr;
    }
    LeaseState state(LeaseId l) const { return aud.state(l); }
    size_t live(LeaseState s) const {
        size_t k = 0;
        for (const auto& l : snap.leases) k += l.state == s;
        return k;
    }
    bool muted(const App& a) const { return sim.value(a.node, Property::StreamMute) > 0.5; }
};

// ---------------------------------------------------------------------------

int configuration() {
    CHECK(Config::reference().validate().empty());
    Config missing = Config::reference();
    missing.rules.pop_back();
    CHECK(missing.validate() == "missing role pair");
    Config twice = Config::reference();
    twice.rules.push_back({"media", "media", Action::Mix, 1.0});
    CHECK(twice.validate().rfind("conflicting rules", 0) == 0);
    Config gain = Config::reference();
    gain.rules[3].gain = 0;  // navigation over media: a duck to silence is a pause
    CHECK(gain.validate().rfind("duck gain out of range", 0) == 0);
    Config queue = Config::reference();
    queue.queueLimit = 0;
    CHECK(queue.validate() == "queue limit is zero");
    Config role = Config::reference();
    role.registrations["browser"] = "web";
    CHECK(role.validate().find("unknown role") != std::string::npos);
    std::puts("PASS configuration: every role pair once, bounded queue, valid gains");
    return 0;
}

int t01MediaStarts() {
    Rig r;
    App radio = r.app(100, "radio");
    CHECK(radio.reg.reason == Reason::None && radio.reg.role == "media" && radio.reg.epoch == 7);
    CHECK(r.view(radio)->node == radio.node && r.muted(radio) && r.eff(radio) == 0);  // no lease: silent
    const Response g = r.ask(radio, FocusMode::Gain);
    CHECK(g.state == LeaseState::Pending && g.reason == Reason::None && g.epoch == 7 && !g.token.empty());
    CHECK(r.state(g.lease) == LeaseState::Pending && r.count(g.lease, Notice::Granted) == 0);
    r.settle();
    CHECK(r.state(g.lease) == LeaseState::Active && r.count(g.lease, Notice::Granted) == 1);
    CHECK(!r.muted(radio) && near(r.eff(radio), 0.65) && near(r.snap.baseGain, 0.65));
    {   // Each published state carries a newer revision than the one before.
        uint64_t last = r.snap.revision;
        r.aud.setUserVolume(Master, 7, 0.6);
        CHECK(r.snap.revision > last);
        last = r.snap.revision;
        r.settle();
        CHECK(r.snap.revision > last && near(r.snap.baseGain, 0.6));
    }
    std::puts("PASS AUD-T01 media starts: granted after the unmute is confirmed, effective 0.6500");
    return 0;
}

int grantAfterConfirmation() {
    Rig r;
    App radio = r.app(100, "radio");
    r.sim.hold(true);
    const Response g = r.ask(radio, FocusMode::Gain);
    r.settle();
    r.advance(400);
    CHECK(r.state(g.lease) == LeaseState::Pending && r.count(g.lease, Notice::Granted) == 0 && r.sim.queued() == 1);
    r.sim.hold(false);
    r.settle();
    CHECK(r.state(g.lease) == LeaseState::Active && r.count(g.lease, Notice::Granted) == 1);

    // The grant order: the duck on the radio is confirmed, then Nina's own stream is
    // unmuted, then that is confirmed, then Active. Playing early, she is not heard.
    App nina = r.app(200, "nina");
    r.sim.hold(true);
    const size_t sent = r.sim.log.size();
    const Response t = r.ask(nina, FocusMode::GainTransientMayDuck, 5000);
    r.settle();
    CHECK(r.sim.queued() == 1 && r.sim.log.back().node == radio.node);  // only the duck so far
    CHECK(r.muted(nina) && r.state(t.lease) == LeaseState::Pending);
    r.sim.hold(false);
    r.settle();
    CHECK(r.state(t.lease) == LeaseState::Active && near(r.sim.value(radio.node, Property::StreamGain), 0.15));
    CHECK(r.sim.log.size() == sent + 2 && r.sim.log[sent].node == radio.node && r.sim.log[sent + 1].node == nina.node);
    std::puts("PASS grant only after the backend confirms: the duck, then her own unmute, then Active");

    // A radio that is not running is not waited for; still its duck is sent before
    // the unmute, whichever node is older.
    for (const bool older : {true, false}) {
        Rig q;
        App a = q.app(older ? 100 : 200, older ? "radio" : "nina"), b = q.app(older ? 200 : 100, older ? "nina" : "radio");
        const App &music = older ? a : b, &voice = older ? b : a;
        q.ask(music, FocusMode::Gain);
        q.settle();
        q.sim.setRunning(music.node, false);
        q.settle();
        q.sim.hold(true);
        const size_t before = q.sim.log.size();
        q.ask(voice, FocusMode::GainTransientMayDuck, 5000);
        q.settle();
        CHECK(q.sim.log.size() == before + 2);
        CHECK(q.sim.log[before].node == music.node && q.sim.log[before].property == Property::StreamGain);
        CHECK(q.sim.log[before + 1].node == voice.node && q.sim.log[before + 1].value == 0);
    }
    std::puts("PASS commands of one pass: what makes a stream quieter goes first");
    return 0;
}

int t02NinaTts() {
    Rig r;
    App radio = r.app(100, "radio");
    const Response m = r.ask(radio, FocusMode::Gain);
    r.settle();
    App nina = r.app(200, "nina");
    const Response t = r.ask(nina, FocusMode::GainTransientMayDuck, 5000);
    CHECK(t.state == LeaseState::Pending);
    r.settle();
    CHECK(r.state(t.lease) == LeaseState::Active && near(r.eff(radio), 0.0975) && near(r.eff(nina), 0.65));
    CHECK(r.count(m.lease, Notice::LossTransientCanDuck) == 1 && r.state(m.lease) == LeaseState::Active);
    CHECK(r.drop(nina, t) == Reason::None);
    r.settle();
    CHECK(near(r.eff(radio), 0.65) && r.count(m.lease, Notice::Restored) == 1 && r.muted(nina));
    std::puts("PASS AUD-T02 Nina TTS: media ducked to 0.0975 and restored to the current base 0.6500");
    return 0;
}

int section7Example() {
    Rig r(mixing(), 0.5);
    CHECK(mixing().validate().empty());
    CHECK(r.aud.setUserVolume(Master, 7, 0.65) == Reason::None);
    App radio = r.app(100, "radio"), nina = r.app(200, "nina"), nav = r.app(300, "navigation");
    r.ask(radio, FocusMode::Gain);
    r.settle();
    const double base = r.eff(radio);
    const Response t = r.ask(nina, FocusMode::GainTransientMayDuck);
    r.settle();
    const double withNina = r.eff(radio);
    const Response n = r.ask(nav, FocusMode::GainTransientMayDuck);
    r.settle();
    const double withBoth = r.eff(radio);
    r.drop(nina, t);
    r.settle();
    const double navOnly = r.eff(radio);
    CHECK(r.aud.setUserVolume(Master, 7, 0.40) == Reason::None);
    r.settle();
    const double newBase = r.eff(radio);
    r.drop(nav, n);
    r.settle();
    const double after = r.eff(radio);
    std::printf("  section 7: %.4f -> %.4f -> %.4f -> %.4f -> %.4f -> %.4f\n", base, withNina, withBoth, navOnly,
                newBase, after);
    CHECK(near(base, 0.65) && near(withNina, 0.0975) && near(withBoth, 0.0975) && near(navOnly, 0.1625));
    CHECK(near(newBase, 0.10) && near(after, 0.40) && near(r.snap.baseGain, 0.40));
    std::puts("PASS section 7 example: 0.6500 0.0975 0.0975 0.1625 0.1000 0.4000 (strongest duck wins)");
    return 0;
}

int t04TwoDucks() {
    for (int order = 0; order < 2; ++order) {
        Rig r(mixing());
        App radio = r.app(100, "radio"), nina = r.app(200, "nina"), nav = r.app(300, "navigation");
        r.ask(radio, FocusMode::Gain);
        const Response t = r.ask(nina, FocusMode::GainTransientMayDuck);
        const Response n = r.ask(nav, FocusMode::GainTransientMayDuck);
        r.settle();
        CHECK(near(r.eff(radio), 0.0975));
        if (order == 0) {
            r.drop(nina, t);
            r.settle();
            CHECK(near(r.eff(radio), 0.1625));  // navigation's 0.25 remains
            r.drop(nav, n);
        } else {
            r.drop(nav, n);
            r.settle();
            CHECK(near(r.eff(radio), 0.0975));  // Nina's 0.15 remains
            r.drop(nina, t);
        }
        r.settle();
        CHECK(near(r.eff(radio), 0.65));
    }
    std::puts("PASS AUD-T04 two duck leases end in either order: the remaining attenuation stays");
    return 0;
}

int t05VolumeWhileDucked() {
    Rig r;
    App radio = r.app(100, "radio"), nina = r.app(200, "nina");
    r.ask(radio, FocusMode::Gain);
    const Response t = r.ask(nina, FocusMode::GainTransientMayDuck);
    r.settle();
    CHECK(near(r.eff(radio), 0.0975));
    CHECK(r.aud.setUserVolume(Master, 7, 0.40) == Reason::None);
    r.settle();
    CHECK(near(r.eff(radio), 0.06) && near(r.snap.baseGain, 0.40));  // the dial shows the base, not the duck
    r.drop(nina, t);
    r.settle();
    CHECK(near(r.eff(radio), 0.40));
    std::puts("PASS AUD-T05 volume changed while ducked: the new base 0.4000 is restored");
    return 0;
}

int t07SourceChange() {
    {   // Another source selected while the radio is suspended: the radio is not resumed.
        Rig r;
        App radio = r.app(100, "radio"), player = r.app(101, "mediaplayer"), nav = r.app(300, "navigation");
        const Response m = r.ask(radio, FocusMode::Gain);
        r.settle();
        const Response n = r.ask(nav, FocusMode::GainTransient);  // no ducking permitted: a pause
        r.settle();
        CHECK(r.state(m.lease) == LeaseState::Suspended && r.count(m.lease, Notice::LossTransient) == 1);
        r.sim.setRunning(radio.node, false);  // the radio pauses
        r.settle();                            // then the prompt's own stream is unmuted
        CHECK(r.state(n.lease) == LeaseState::Active);
        const Response p = r.ask(player, FocusMode::Gain);
        CHECK(p.state == LeaseState::Delayed);  // it waits for the prompt, not plays under it
        r.drop(nav, n);
        r.settle();
        CHECK(r.state(m.lease) == LeaseState::Revoked && r.last(m.lease)->reason == Reason::Preempted);
        CHECK(r.count(m.lease, Notice::Restored) == 0 && r.muted(radio));
        CHECK(r.state(p.lease) == LeaseState::Active && near(r.eff(player), 0.65));
    }
    {   // The user changes the radio's own source while suspended.
        Rig r;
        App radio = r.app(100, "radio"), nav = r.app(300, "navigation");
        const Response m = r.ask(radio, FocusMode::Gain);
        r.settle();
        const Response n = r.ask(nav, FocusMode::GainTransient);
        r.sim.setRunning(radio.node, false);
        r.settle();
        CHECK(r.aud.reportIntent(radio.id, radio.reg.stream, Intent::SourceChanged) == Reason::None);
        CHECK(r.state(m.lease) == LeaseState::Revoked && r.last(m.lease)->reason == Reason::UserIntent);
        r.drop(nav, n);
        r.settle();
        CHECK(r.count(m.lease, Notice::Restored) == 0 && r.muted(radio));
    }
    {   // A manual pause during the interruption is not undone by the release.
        Rig r;
        App radio = r.app(100, "radio"), nav = r.app(300, "navigation");
        const Response m = r.ask(radio, FocusMode::Gain);
        r.settle();
        const Response n = r.ask(nav, FocusMode::GainTransient);
        r.sim.setRunning(radio.node, false);
        r.settle();
        r.aud.reportIntent(radio.id, radio.reg.stream, Intent::Paused);
        r.drop(nav, n);
        r.settle();
        CHECK(r.state(m.lease) == LeaseState::Active && r.count(m.lease, Notice::Restored) == 1);
        CHECK(!r.last(m.lease)->resume);
    }
    std::puts("PASS AUD-T07 source changed during an interruption: the old source is not resumed");
    return 0;
}

// A call is no role of the car's yet (IVX-AUD §6): the test gives it one, that pauses all else.
// §19's example of a call that pauses every other source and delays whoever comes during it (AUD-T06); the
// reference's own call ducks instead (callRole below).
Config withCall() {
    Config c = Config::reference();
    for (auto& r : c.rules) {
        if (r.incoming == "call") r.action = r.existing == "call" ? Action::Delay : Action::Pause;
        else if (r.existing == "call") r.action = Action::Delay;
        if (r.incoming == "call" || r.existing == "call") r.gain = 1.0;
    }
    c.registrations["phone"] = "call";
    return c;
}

int t06PauseDuringCall() {
    for (const bool before : {false, true}) {  // paused in the call, or before it
        Rig r(withCall());
        App radio = r.app(100, "radio"), phone = r.app(400, "phone");
        const Response m = r.ask(radio, FocusMode::Gain);
        r.settle();
        CHECK(r.state(m.lease) == LeaseState::Active);
        const auto pause = [&] {
            CHECK(r.aud.reportIntent(radio.id, radio.reg.stream, Intent::Paused) == Reason::None);
            return 0;
        };
        if (before) {
            if (pause()) return 1;
            r.sim.setRunning(radio.node, false);
            r.settle();
        }
        const Response c = r.ask(phone, FocusMode::GainTransient);
        r.sim.setRunning(radio.node, false);
        r.settle();
        CHECK(r.state(c.lease) == LeaseState::Active && r.state(m.lease) == LeaseState::Suspended);
        if (!before && pause()) return 1;
        r.drop(phone, c);
        r.settle();
        CHECK(r.last(m.lease)->notice == Notice::Restored && !r.last(m.lease)->resume);
    }
    {   // The control: nobody paused it, so it may go on.
        Rig r(withCall());
        App radio = r.app(100, "radio"), phone = r.app(400, "phone");
        const Response m = r.ask(radio, FocusMode::Gain);
        r.settle();
        const Response c = r.ask(phone, FocusMode::GainTransient);
        r.sim.setRunning(radio.node, false);
        r.settle();
        r.drop(phone, c);
        r.settle();
        CHECK(r.last(m.lease)->notice == Notice::Restored && r.last(m.lease)->resume);
    }
    std::puts("PASS AUD-T06 user pauses during call: no automatic resume");
    std::puts("PASS HMI-T12 manual pause before interruption: playback remains paused");
    return 0;
}

int t03NavigationOverHerVoice() {
    Rig r;
    App nina = r.app(200, "nina"), nav = r.app(300, "navigation");
    const Response t = r.ask(nina, FocusMode::GainTransientMayDuck);
    r.settle();
    CHECK(r.state(t.lease) == LeaseState::Active && r.eff(nina) > 0);
    const Response n = r.ask(nav, FocusMode::GainTransientMayDuck);
    r.settle();
    // She is told first, and nothing of the prompt is heard while she still sounds.
    CHECK(r.state(t.lease) == LeaseState::Suspended && r.count(t.lease, Notice::LossTransient) == 1);
    CHECK(r.state(n.lease) != LeaseState::Active && r.muted(nav));
    r.sim.setRunning(nina.node, false);
    r.settle();
    CHECK(r.state(n.lease) == LeaseState::Active && !r.muted(nav));
    const Response again = r.ask(nina, FocusMode::GainTransientMayDuck);  // she begins anew under the prompt
    r.settle();
    CHECK(r.state(again.lease) != LeaseState::Active);
    std::puts("PASS AUD-T03 navigation overlaps TTS: she stops, then the prompt; never both");
    return 0;
}

int t14ClaimedRole() {
    Rig r(withCall());
    App radio = r.app(100, "radio");
    const Response m = r.ask(radio, FocusMode::Gain);
    r.settle();
    // The role is the configuration's by who the client is, whatever it calls its stream.
    const Registered none = r.aud.registerStream({700, "browser"}, "call");
    CHECK(none.reason != Reason::None && none.role.empty() && none.token.empty());
    const Registered plain = r.aud.registerStream({701, "mediaplayer"}, "call");
    CHECK(plain.reason == Reason::None && plain.role == "media");
    CHECK(r.aud.request({700, "browser"}, none.stream, none.token, r.aud.epoch(), FocusMode::GainTransient, 0).state == LeaseState::Denied);
    r.settle();
    CHECK(r.state(m.lease) == LeaseState::Active && near(r.eff(radio), 0.65));
    std::puts("PASS AUD-T14 unauthorized client claims call role: denied");
    return 0;
}

int t12OwnerDies() {
    Rig r;
    App radio = r.app(100, "radio"), nina = r.app(200, "nina");
    r.ask(radio, FocusMode::Gain);
    const Response t = r.ask(nina, FocusMode::GainTransientMayDuck);
    r.settle();
    CHECK(near(r.eff(radio), 0.0975));
    r.aud.clientGone(200);
    r.settle();
    CHECK(r.state(t.lease) == LeaseState::Revoked && r.last(t.lease)->reason == Reason::OwnerGone);
    CHECK(near(r.eff(radio), 0.65) && r.snap.leases.size() == 1);
    // Her node, if it lingers, is unbound now: shown, and muted by default.
    CHECK(r.snap.unbound.size() == 1 && r.snap.unbound[0].node == nina.node && r.snap.unbound[0].muted);
    CHECK(r.aud.release(nina.id, t.lease, t.token, 7) == Reason::None);  // late release: idempotent
    std::puts("PASS AUD-T12 TTS process dies: lease revoked, duck removed, stray node muted");
    return 0;
}

int t13ExpiryAndRelease() {
    Rig r;
    App radio = r.app(100, "radio"), nina = r.app(200, "nina");
    const Response m = r.ask(radio, FocusMode::Gain);
    const Response t = r.ask(nina, FocusMode::GainTransientMayDuck, 3000);
    r.settle();
    r.advance(2999);
    CHECK(r.state(t.lease) == LeaseState::Active);
    r.advance(1);
    r.settle();
    CHECK(r.state(t.lease) == LeaseState::Revoked && r.last(t.lease)->reason == Reason::Expired);
    CHECK(near(r.eff(radio), 0.65));
    size_t before = r.events.size();
    CHECK(r.drop(nina, t) == Reason::None && r.events.size() == before);  // after expiry: nothing

    // Cross-client release is refused; duplicate release changes nothing.
    CHECK(r.aud.release(nina.id, m.lease, m.token, 7) == Reason::NotOwner && r.state(m.lease) == LeaseState::Active);
    CHECK(r.drop(radio, m) == Reason::None && r.state(m.lease) == LeaseState::Released);
    before = r.events.size();
    CHECK(r.drop(radio, m) == Reason::None && r.events.size() == before);
    r.settle();
    CHECK(r.muted(radio) && r.snap.leases.empty());

    // A long-lived lease lives by renewal; a transient one cannot be renewed.
    const Response g = r.ask(radio, FocusMode::Gain);
    r.settle();
    r.advance(20000);
    CHECK(r.aud.renew(radio.id, g.lease, g.token, 7) == Reason::None);
    r.advance(20000);
    CHECK(r.state(g.lease) == LeaseState::Active);
    r.advance(10000);
    CHECK(r.state(g.lease) == LeaseState::Revoked && r.last(g.lease)->reason == Reason::Expired);
    const Response u = r.ask(nina, FocusMode::GainTransientMayDuck, 1000);
    CHECK(r.aud.renew(nina.id, u.lease, u.token, 7) == Reason::Denied);
    std::puts("PASS AUD-T13 expiry and duplicate release: idempotent, cross-client refused, renewal bounded");
    return 0;
}

int t15StaleAfterRestart() {
    Rig r;
    App radio = r.app(100, "radio");
    const Response m = r.ask(radio, FocusMode::Gain);
    r.settle();
    // Within this epoch: a wrong token is stale, for streams and for leases.
    CHECK(r.aud.request(radio.id, radio.reg.stream, "forged", 7, FocusMode::Gain).reason == Reason::StaleToken);
    CHECK(r.aud.release(radio.id, m.lease, "forged", 7) == Reason::StaleToken);
    CHECK(r.aud.request(radio.id, radio.reg.stream, radio.reg.token, 6, FocusMode::Gain).reason == Reason::StaleEpoch);
    CHECK(r.state(m.lease) == LeaseState::Active);

    // AUD restarts (epoch 8): nothing of epoch 7 is accepted, no grant survives.
    SeqEntropy other(0x9876);
    Policy aud(Config::reference(), r.sim, r.clock, other, 8);
    Snapshot snap;
    aud.connect(nullptr, [&](const Snapshot& s) { snap = s; });
    r.sim.attach(aud);
    r.sim.start();
    while (r.sim.pump()) {}
    aud.tick();
    CHECK(aud.request(radio.id, radio.reg.stream, radio.reg.token, 7, FocusMode::Gain).reason == Reason::StaleEpoch);
    CHECK(aud.release(radio.id, m.lease, m.token, 7) == Reason::StaleEpoch);
    CHECK(aud.request(radio.id, radio.reg.stream, radio.reg.token, 8, FocusMode::Gain).reason == Reason::UnknownStream);
    CHECK(aud.release(radio.id, m.lease, m.token, 8) == Reason::UnknownLease);
    CHECK(snap.leases.empty() && snap.unbound.size() == 1 && r.sim.value(radio.node, Property::StreamMute) > 0.5);
    const Registered again = aud.registerStream(radio.id, "radio");
    CHECK(again.epoch == 8 && again.token != radio.reg.token);
    std::puts("PASS AUD-T15 stale token after restart: rejected; no live grant persists");
    return 0;
}

int t33RapidRequests() {
    auto run = [](std::vector<std::string>& trace) -> int {
        Config c = Config::reference();
        c.queueLimit = 2;
        Rig r(c);
        App nav = r.app(300, "navigation");
        std::vector<App> ninas;
        for (uint64_t pid = 200; pid < 205; ++pid) ninas.push_back(r.app(pid, "nina"));
        const Response n = r.ask(nav, FocusMode::GainTransientMayDuck);
        r.settle();
        std::vector<Response> asked;
        for (const App& a : ninas) asked.push_back(r.ask(a, FocusMode::GainTransientMayDuck, 4000));
        CHECK(asked[0].state == LeaseState::Delayed && asked[1].state == LeaseState::Delayed);
        for (size_t i = 2; i < asked.size(); ++i)
            CHECK(asked[i].state == LeaseState::Denied && asked[i].reason == Reason::QueueFull);
        CHECK(r.live(LeaseState::Delayed) == 2);
        r.drop(nav, n);
        r.settle();
        // Admitted first in first out; Nina replaces Nina: the newest one speaks.
        CHECK(r.state(asked[0].lease) == LeaseState::Revoked && r.last(asked[0].lease)->reason == Reason::Preempted);
        CHECK(r.state(asked[1].lease) == LeaseState::Active);
        // The same stream asking again and again holds one lease.
        App radio = r.app(100, "radio");
        std::vector<Response> burst;
        for (int i = 0; i < 10; ++i) burst.push_back(r.ask(radio, FocusMode::Gain));
        r.settle();
        size_t radioLeases = 0;
        for (const auto& l : r.snap.leases) radioLeases += l.stream == radio.reg.stream;
        CHECK(radioLeases == 1 && r.state(burst.back().lease) == LeaseState::Active);
        CHECK(r.last(burst[0].lease)->reason == Reason::Superseded);
        // A delayed request is not kept forever (validity 5000 ms).
        r.sim.setRunning(ninas[1].node, false);  // the suspended Nina pauses for the prompt
        const Response nav2 = r.ask(nav, FocusMode::GainTransientMayDuck);
        r.settle();
        CHECK(r.state(nav2.lease) == LeaseState::Active);
        const Response late = r.ask(ninas[0], FocusMode::GainTransientMayDuck);
        CHECK(late.state == LeaseState::Delayed);
        r.advance(4999);
        CHECK(r.state(late.lease) == LeaseState::Delayed);
        r.advance(1);
        CHECK(r.state(late.lease) == LeaseState::Revoked && r.last(late.lease)->reason == Reason::Expired);
        for (const auto& e : r.events)
            trace.push_back(std::to_string(e.lease) + name(e.state) + name(e.notice) + name(e.reason));
        return 0;
    };
    std::vector<std::string> a, b;
    CHECK(run(a) == 0 && run(b) == 0);
    CHECK(!a.empty() && a == b);
    std::puts("PASS AUD-T33 rapid focus requests: deterministic, queue bounded at 2, one lease per stream");
    return 0;
}

int failureAndTimeout() {
    {   // The backend cannot duck the radio: Nina's pending lease is revoked.
        Rig r;
        App radio = r.app(100, "radio"), nina = r.app(200, "nina");
        r.ask(radio, FocusMode::Gain);
        r.settle();
        r.sim.failNext(radio.node, Property::StreamGain);
        const Response t = r.ask(nina, FocusMode::GainTransientMayDuck);
        r.settle();
        CHECK(r.state(t.lease) == LeaseState::Revoked && r.last(t.lease)->reason == Reason::BackendFailed);
        CHECK(r.count(t.lease, Notice::Loss) == 1 && r.count(t.lease, Notice::Granted) == 0);
        CHECK(near(r.eff(radio), 0.65) && r.muted(nina));
    }
    {   // The backend never answers: revoked at the bound, not before, not later.
        Rig r;
        App radio = r.app(100, "radio"), nina = r.app(200, "nina");
        r.ask(radio, FocusMode::Gain);
        r.settle();
        r.sim.dropNext(radio.node, Property::StreamGain);
        const Response t = r.ask(nina, FocusMode::GainTransientMayDuck);
        r.settle();
        r.advance(500);
        CHECK(r.state(t.lease) == LeaseState::Pending);
        r.advance(1);
        CHECK(r.state(t.lease) == LeaseState::Revoked && r.last(t.lease)->reason == Reason::BackendTimeout);
        CHECK(r.count(t.lease, Notice::Granted) == 0);
    }
    {   // Nothing in flight, yet the grant is impossible: a lease-less stream that keeps
        // playing (mute without lease configured off). The lease's own bound revokes it.
        Config c = Config::reference();
        c.muteWithoutLease = false;
        Rig r(c);
        App radio = r.app(100, "radio"), nav = r.app(300, "navigation");
        const Response n = r.ask(nav, FocusMode::GainTransient);
        r.settle();
        CHECK(r.sim.queued() == 0 && !r.muted(radio));
        r.advance(1000);  // two confirmations: what it silences, then its own stream
        CHECK(r.state(n.lease) == LeaseState::Pending);
        r.advance(1);
        CHECK(r.state(n.lease) == LeaseState::Revoked && r.last(n.lease)->reason == Reason::BackendTimeout);
    }
    {   // A command lost during reconciliation after a backend restart: at its bound it
        // counts as failed, reconciliation ends and the leases come back.
        Rig r;
        App radio = r.app(100, "radio");
        const Response m = r.ask(radio, FocusMode::Gain);
        r.settle();
        r.aud.setUserVolume(Master, 7, 0.5);
        r.sim.hold(true);
        r.sim.start();  // the master command was queued in the old epoch: lost with it
        r.sim.dropNext(MasterNode, Property::MasterGain);
        r.sim.hold(false);
        r.settle();
        CHECK(r.state(m.lease) == LeaseState::Suspended);
        r.advance(501);
        r.settle();
        CHECK(r.state(m.lease) == LeaseState::Active && r.count(m.lease, Notice::Restored) == 1);
    }
    std::puts("PASS backend failure and timeout revoke a pending lease (confirm bound 500 ms)");
    return 0;
}

int pauseBound() {
    {   // The radio never pauses: muted at the bound, then the prompt is granted.
        Rig r;
        App radio = r.app(100, "radio"), nav = r.app(300, "navigation");
        r.ask(radio, FocusMode::Gain);
        r.settle();
        const Millis t0 = r.clock.t;
        const Response n = r.ask(nav, FocusMode::GainTransient);
        r.settle();
        r.advance(999);
        r.settle();
        CHECK(r.state(n.lease) == LeaseState::Pending && !r.muted(radio));
        r.advance(1);
        r.settle();
        CHECK(r.muted(radio) && r.state(n.lease) == LeaseState::Active);
        CHECK(r.clock.t - t0 <= 1000 + 500);
    }
    {   // The radio pauses in time: granted at once, no graph mute.
        Rig r;
        App radio = r.app(100, "radio"), nav = r.app(300, "navigation");
        r.ask(radio, FocusMode::Gain);
        r.settle();
        const Response n = r.ask(nav, FocusMode::GainTransient);
        r.settle();
        r.advance(100);
        const size_t sent = r.sim.log.size();
        r.sim.setRunning(radio.node, false);
        r.settle();
        CHECK(r.state(n.lease) == LeaseState::Active && !r.muted(radio));
        for (size_t i = sent; i < r.sim.log.size(); ++i)
            CHECK(!(r.sim.log[i].node == radio.node && r.sim.log[i].property == Property::StreamMute));
    }
    std::puts("PASS client-did-not-pause bound 1000 ms: the winner never waits longer, then graph mute");
    return 0;
}

int secondWriter() {
    {   // Two changes within the window: a fight. Published, re-applied once, then
        // degraded with no write loop; the rest of AUD keeps working.
        Rig r;
        App radio = r.app(100, "radio"), nina = r.app(200, "nina");
        r.ask(radio, FocusMode::Gain);
        r.ask(nina, FocusMode::GainTransientMayDuck);
        r.settle();
        r.sim.write(radio.node, Property::StreamGain, 0.9);  // someone else moves the duck
        CHECK(near(r.eff(radio), 0.585) && !r.snap.degraded);  // the actual state is published
        r.settle();
        CHECK(near(r.sim.value(radio.node, Property::StreamGain), 0.15));  // re-applied
        r.advance(1000);
        const size_t sent = r.sim.log.size();
        r.sim.write(radio.node, Property::StreamGain, 0.8);
        r.settle();
        CHECK(r.snap.degraded && r.sim.log.size() == sent && near(r.eff(radio), 0.52));
        // A request that needs the degraded property is not granted; it ends at its bound.
        App nav = r.app(300, "navigation");
        const Response n = r.ask(nav, FocusMode::GainTransientMayDuck);
        CHECK(n.state == LeaseState::Pending);
        r.settle();
        r.advance(2000);  // it also pauses Nina: two confirmations + the pause bound
        CHECK(r.state(n.lease) == LeaseState::Pending);
        r.advance(1);
        CHECK(r.state(n.lease) == LeaseState::Revoked && r.last(n.lease)->reason == Reason::BackendDegraded);
        // The master control still works.
        CHECK(r.aud.setUserVolume(Master, 7, 0.4) == Reason::None);
        r.settle();
        CHECK(near(r.snap.baseGain, 0.4));
    }
    {   // Changes further apart than the window are separate incidents: each re-applied.
        Rig r;
        App radio = r.app(100, "radio");
        r.ask(radio, FocusMode::Gain);
        r.settle();
        for (int i = 0; i < 3; ++i) {
            r.sim.write(radio.node, Property::StreamGain, 0.7);
            r.settle();
            CHECK(!r.snap.degraded && near(r.sim.value(radio.node, Property::StreamGain), 1.0));
            r.advance(2001);
        }
    }
    {   // A degraded property is tried again after the quiet period; if it holds, it is
        // no longer degraded. A change right after the retry is a fight again.
        Config c = Config::reference();
        c.leaseTtl = 600000;  // the radio's lease outlives the quiet periods
        Rig r(c);
        App radio = r.app(100, "radio");
        r.ask(radio, FocusMode::Gain);
        r.settle();
        r.sim.write(radio.node, Property::StreamGain, 0.7);
        r.settle();
        r.sim.write(radio.node, Property::StreamGain, 0.6);
        r.settle();
        CHECK(r.snap.degraded);
        r.advance(29999);
        r.settle();
        CHECK(r.snap.degraded && near(r.sim.value(radio.node, Property::StreamGain), 0.6));
        const size_t sent = r.sim.log.size();
        r.advance(1);
        r.settle();
        CHECK(!r.snap.degraded && r.sim.log.size() == sent + 1);  // one write
        CHECK(near(r.sim.value(radio.node, Property::StreamGain), 1.0));
        App nina = r.app(200, "nina");
        const Response t = r.ask(nina, FocusMode::GainTransientMayDuck);
        r.settle();
        CHECK(r.state(t.lease) == LeaseState::Active);  // focus management is back
        r.drop(nina, t);
        r.settle();
        r.sim.write(radio.node, Property::StreamGain, 0.5);
        r.settle();
        r.advance(30000);  // quiet again, retried
        r.settle();
        CHECK(!r.snap.degraded);
        r.advance(500);
        r.sim.write(radio.node, Property::StreamGain, 0.5);  // right after the retry
        r.settle();
        CHECK(r.snap.degraded);
        r.sim.start();  // a backend restart clears it too
        r.settle();
        CHECK(!r.snap.degraded);
    }
    {   // The session manager's hook mutes a new stream late, after AUD's unmute: one
        // outside change, so AUD unmutes once more and the lease stays active.
        Rig r;
        const App radio = r.app(100, "radio");
        const Response play = r.ask(radio, FocusMode::Gain);
        r.settle();
        CHECK(r.state(play.lease) == LeaseState::Active && !r.muted(radio));
        const size_t sent = r.sim.log.size(), told = r.events.size();
        r.sim.write(radio.node, Property::StreamMute, 1);
        r.settle();
        CHECK(!r.muted(radio) && r.sim.log.size() == sent + 1);
        CHECK(r.state(play.lease) == LeaseState::Active && !r.snap.degraded && r.events.size() == told);
    }
    {   // A client raises its own volume while ducked: AUD's gain stands and is undone.
        // Said while it lasts; nothing is written, and nobody is refused for it.
        Rig r;
        const App radio = r.app(100, "radio"), nina = r.app(200, "nina");
        const Response play = r.ask(radio, FocusMode::Gain), t = r.ask(nina, FocusMode::GainTransientMayDuck);
        r.settle();
        r.sim.ownVolume(radio.node, 0.5);
        CHECK(!r.snap.degraded);
        r.sim.ownVolume(radio.node, 1.0);
        CHECK(!r.snap.degraded);
        const size_t sent = r.sim.log.size();
        r.sim.ownVolume(radio.node, 4.0);
        r.settle();
        CHECK(r.snap.degraded && r.sim.log.size() == sent);
        CHECK(r.state(play.lease) == LeaseState::Active && r.state(t.lease) == LeaseState::Active);
        r.drop(nina, t);
        const Response again = r.ask(nina, FocusMode::GainTransientMayDuck);
        r.settle();
        CHECK(r.state(again.lease) == LeaseState::Active && r.snap.degraded);
        r.sim.start();  // a restart's snapshot carries it
        r.settle();
        CHECK(r.snap.degraded);
        r.sim.ownVolume(radio.node, 0.8);
        CHECK(!r.snap.degraded);
        r.sim.addStream({0, 900, "loud", "Music", "", true, 1.0, false, "", 4.0});  // not bound: muted, no matter
        r.settle();
        CHECK(!r.snap.degraded);
    }
    std::puts("PASS second writer: a late hook mute is undone once, the lease stays active; a fight within 2000 ms degrades that property only; apart, re-applied; retried after 30000 ms quiet");
    return 0;
}

int backendRestart() {
    Rig r;
    App radio = r.app(100, "radio"), nina = r.app(200, "nina");
    const Response m = r.ask(radio, FocusMode::Gain);
    const Response t = r.ask(nina, FocusMode::GainTransientMayDuck, 10000);
    r.settle();
    const uint64_t old = r.sim.epoch();
    r.sim.hold(true);
    r.aud.setUserVolume(Master, 7, 0.5);  // a command in flight in the old epoch
    const uint64_t inflight = r.sim.log.back().request;
    r.sim.start();
    r.sim.hold(false);
    CHECK(r.state(m.lease) == LeaseState::Suspended && r.state(t.lease) == LeaseState::Suspended);
    CHECK(r.last(t.lease)->reason == Reason::BackendRestarted && r.count(t.lease, Notice::LossTransient) == 1);
    const size_t ignored = r.snap.ignored;
    r.aud.applied(old, inflight, 0.5);           // a confirmation from the old epoch: dropped
    r.aud.observed(old, {radio.node, Property::StreamGain, 1.0});
    CHECK(r.snap.ignored == ignored + 2 && r.state(t.lease) == LeaseState::Suspended);
    r.settle();
    for (const auto& c : r.sim.log)  // the duck held through reconciliation: never raised
        CHECK(!(c.epoch == r.sim.epoch() && c.node == radio.node && c.property == Property::StreamGain));
    CHECK(r.state(m.lease) == LeaseState::Active && r.state(t.lease) == LeaseState::Active);
    CHECK(r.count(t.lease, Notice::Restored) == 1 && near(r.eff(radio), 0.5 * 0.15));
    {   // A new source selected while every lease is suspended for a restart replaces
        // the suspended one: the old source is not restored after reconciliation.
        Rig q;
        App a = q.app(100, "radio"), b = q.app(101, "mediaplayer");
        const Response first = q.ask(a, FocusMode::Gain);
        q.settle();
        q.sim.hold(true);
        q.aud.setUserVolume(Master, 7, 0.5);  // lost with the old epoch:
        q.sim.start();                                    // reconciliation has work to do
        const Response second = q.ask(b, FocusMode::Gain);
        CHECK(second.state == LeaseState::Pending && q.state(first.lease) == LeaseState::Revoked);
        q.sim.hold(false);
        q.settle();
        CHECK(q.state(second.lease) == LeaseState::Active && q.count(first.lease, Notice::Restored) == 0 && q.muted(a));
    }
    std::puts("PASS backend restart: leases suspended until reconciled, old-epoch confirmations dropped");
    return 0;
}

int bindingAndUnbound() {
    {   // A token names the registration, the pid must match: a token alone is not enough.
        Rig r;
        App radio = r.app(100, "radio", false);
        const uint64_t spoof = r.sim.addStream({0, 999, "browser", "Music", radio.reg.token, true, 1.0, false});
        r.settle();
        CHECK(r.view(radio)->node == 0 && r.snap.unbound.size() == 1 && r.snap.unbound[0].node == spoof);
        CHECK(r.snap.unbound[0].muted && r.snap.unbound[0].app == "browser");  // unbound: muted by default
        const uint64_t own = r.sim.addStream({0, 100, "radio", "Music", radio.reg.token, true, 1.0, false});
        r.settle();
        CHECK(r.view(radio)->node == own);
        // No token: bound only when the pid has exactly one unbound registration.
        App a = r.app(400, "mediaplayer", false), b = r.app(400, "mediaplayer", false);
        const uint64_t anon = r.sim.addStream({0, 400, "mediaplayer", "Music", "", true, 1.0, false});
        r.settle();
        CHECK(r.view(a)->node == 0 && r.view(b)->node == 0 && r.snap.unbound.size() == 2);
        (void)anon;
        App single = r.app(500, "radio", false);
        r.sim.addStream({0, 500, "radio", "Music", "", true, 1.0, false});
        r.settle();
        CHECK(r.view(single)->node != 0);
        CHECK(r.aud.registerStream({600, "browser"}, "web").reason == Reason::UnknownApp);
    }
    {   // Allowing unbound streams is a configuration value.
        Config c = Config::reference();
        c.unbound = UnboundPolicy::Allow;
        Rig r(c);
        const uint64_t stray = r.sim.addStream({0, 999, "browser", "Music", "", true, 1.0, false});
        r.settle();
        CHECK(r.snap.unbound.size() == 1 && !r.snap.unbound[0].muted && r.sim.value(stray, Property::StreamMute) == 0);
    }
    std::puts("PASS binding by token and pid; unbound streams shown and muted unless configured");
    return 0;
}

int controlAndContext() {
    Rig r;
    App radio = r.app(100, "radio");
    r.ask(radio, FocusMode::Gain);
    r.settle();
    // The preapproved local control works before L8 installs anything.
    CHECK(r.snap.binding == (Binding{"systemui.master", 1}));
    CHECK(r.aud.setUserVolume({"knob.left.call", 1}, 7, 0.3) == Reason::StaleBinding);
    CHECK(r.aud.setUserVolume({"systemui.master", 0}, 7, 0.3) == Reason::StaleBinding);  // older revision
    CHECK(r.aud.setUserVolume(Master, 6, 0.3) == Reason::StaleEpoch);
    CHECK(r.aud.setUserVolume(Master, 7, 1.5) == Reason::InvalidValue);
    r.settle();
    CHECK(near(r.snap.baseGain, 0.65));
    // A new binding with a newer revision replaces it; an older one is refused.
    CHECK(r.aud.installBinding({"knob.left.media", 2}) == Reason::None);
    CHECK(r.aud.installBinding({"systemui.master", 1}) == Reason::StaleBinding);
    CHECK(r.aud.installBinding({"knob.left.call", 2}) == Reason::StaleBinding);
    CHECK(r.aud.setUserVolume(Master, 7, 0.3) == Reason::StaleBinding);
    CHECK(r.aud.setUserVolume({"knob.left.media", 1}, 7, 0.3) == Reason::StaleBinding);
    CHECK(r.aud.setUserMute({"knob.left.media", 2}, 7, true) == Reason::None);
    r.settle();
    CHECK(r.snap.userMute && r.eff(radio) == 0 && near(r.snap.baseGain, 0.65));
    CHECK(r.snap.binding == (Binding{"knob.left.media", 2}));
    // Relative steps count from where AUD is taking the value, not the confirmed one.
    const Binding media{"knob.left.media", 2};
    r.sim.hold(true);
    CHECK(r.aud.stepUserVolume(media, 7, 1) == Reason::None && r.aud.stepUserVolume(media, 7, 1) == Reason::None);
    CHECK(near(r.snap.baseGain, 0.65));  // the display stays on the confirmed value
    r.sim.hold(false);
    r.settle();
    CHECK(near(r.snap.baseGain, 0.75));
    CHECK(r.aud.stepUserVolume(media, 7, -100) == Reason::None && r.aud.stepUserVolume(Master, 7, 1) == Reason::StaleBinding);
    r.settle();
    CHECK(near(r.snap.baseGain, 0.0));
    // L8 activity is recorded for correlation only: no command, no focus event.
    const size_t sent = r.sim.log.size(), events = r.events.size();
    r.aud.observeActivity({"activity:radio", 3, "radio.full", 41});
    CHECK(r.snap.activity.revision == 41 && r.sim.log.size() == sent && r.events.size() == events);
    std::puts("PASS master control under the installed binding (identity and revision); L8 context observed, not acted on");
    return 0;
}

int tokens() {
    // Tokens come from the injected source: the same epoch and the same count of
    // streams give unrelated tokens under different sources.
    FakeClock clock;
    SimulatedBackend a, b;
    SeqEntropy ea(1), eb(2);
    Policy pa(Config::reference(), a, clock, ea, 7), pb(Config::reference(), b, clock, eb, 7);
    const Registered ra = pa.registerStream({100, "radio"}, "radio");
    const Registered rb = pb.registerStream({100, "radio"}, "radio");
    CHECK(ra.stream == rb.stream && ra.token != rb.token && ra.token.size() == 32);
    std::puts("PASS tokens are 128 bits from the injected source, not derived from epoch and count");
    return 0;
}

int units() {
    CHECK(unitOf("0::/system.slice/mpd.service\n") == "mpd.service");
    CHECK(unitOf("0::/system.slice/system-nina\\x2dplugin.slice/nina-plugin@web-radio.service\n") ==
          "nina-plugin@web-radio.service");
    CHECK(unitOf("0::/system.slice/evil.service/mpd.service\n") == "evil.service");  // a group it made itself
    CHECK(unitOf("0::/system.slice/evil.scope/mpd.service\n").empty());
    CHECK(unitOf("0::/user.slice/user-1001.slice/user@1001.service/app.slice/mpd.service\n").empty());
    CHECK(unitOf("1:name=x:/system.slice/mpd.service\n").empty() && unitOf("0::/\n").empty() && unitOf("").empty());
    // Below Theia's supervisor the user says it, and never the group: they are all the supervisor's own user's (IVX-PLT-SUP §5b).
    const std::string child = "0::/system.slice/theia-supervisor.service/nina/nina-core\n";
    CHECK(ownerOf(child, "nina") == "user:nina" && ownerOf(child, "ivx-other") == "user:ivx-other");
    CHECK(ownerOf(child, "").empty() && ownerOf(child, "root").empty() && ownerOf(child, "theia").empty());
    CHECK(ownerOf("0::/system.slice/mpd.service\n", "nina") == "mpd.service");  // a unit's process is its unit's, whoever runs it
    CHECK(ownerOf("0::/user.slice/user-1001.slice/session-3.scope\n", "nina").empty() && ownerOf("", "nina").empty());
    CHECK(userName(0) == "root" && userName(Nobody).empty() && ownerOfProcess(0, 0).empty());
    std::puts("PASS a process's unit is the outermost system service of its control group");
    return 0;
}

// Who asks (the plugin's host) and whose stream it is (the player) are two processes.
int systemPart() {
    Config c = Config::reference();
    c.services["mpd"] = {"mpd.service", "media", {"web-radio", "podcasts"}};
    CHECK(c.validate().empty());
    auto wrong = c;
    wrong.services["other"] = {"mpd.service", "media", {}};
    CHECK(wrong.validate().find("two services") == 0);
    wrong = c;
    wrong.services["mpd"].role = "loudest";
    CHECK(wrong.validate().find("unknown role") != std::string::npos);

    Rig r(c);
    const ClientId host{100, "web-radio"}, second{200, "podcasts"}, stranger{300, "radio"};
    CHECK(r.aud.registerService(stranger, "mpd").reason == Reason::UnknownStream);
    CHECK(r.aud.registerService(host, "navigation-voice").reason == Reason::UnknownStream);
    App a;
    a.id = host;
    a.reg = r.aud.registerService(host, "mpd");
    CHECK(a.reg.reason == Reason::None && a.reg.role == "media");
    CHECK(r.aud.registerService(second, "mpd").reason == Reason::InUse);

    // Streams that are not mpd's: the host's own, one that claims mpd's name and
    // token, and one in another unit. None of them is the plugin's.
    r.sim.addStream({0, 100, "mpd", "Music", "", true, 1.0, false, "nina-plugin@web-radio.service"});
    r.sim.addStream({0, 666, "mpd", "Music", a.reg.token, true, 1.0, false, ""});
    r.sim.addStream({0, 667, "mpd", "Music", a.reg.token, true, 1.0, false, "evil.service"});
    r.settle();
    const Response lease = r.ask(a, FocusMode::Gain);
    r.settle();
    CHECK(r.state(lease.lease) == LeaseState::Active && r.view(a)->node == 0 && r.snap.unbound.size() == 3);
    for (const auto& u : r.snap.unbound) CHECK(u.muted);

    // The player, in a process nobody announced; then a restart in another one.
    const auto first = r.sim.addStream({0, 929, "Music Player Daemon", "Music", "", true, 1.0, false, "mpd.service"});
    r.settle();
    CHECK(r.view(a)->node == first && r.eff(a) > 0);
    const auto next = r.sim.addStream({0, 1040, "Music Player Daemon", "Music", "", true, 1.0, false, "mpd.service"});
    r.settle();
    CHECK(r.view(a)->node == first);  // one stream at a time
    r.sim.removeStream(first);
    r.settle();
    CHECK(r.view(a)->node == next && r.eff(a) > 0 && r.state(lease.lease) == LeaseState::Active);

    // The host dies: its lease ends, the player is silent, and another may take over.
    r.aud.clientGone(100);
    r.settle();
    CHECK(r.state(lease.lease) == LeaseState::Revoked && r.last(lease.lease)->reason == Reason::OwnerGone);
    CHECK(r.snap.unbound.size() == 4);
    for (const auto& u : r.snap.unbound) CHECK(u.muted);
    App b;
    b.id = second;
    b.reg = r.aud.registerService(second, "mpd");
    r.settle();
    CHECK(b.reg.reason == Reason::None && r.view(b)->node == next && near(r.eff(b), 0));
    std::puts("PASS a system part's stream is known by its unit; one client speaks for it; a claim binds nothing");
    return 0;
}

// A part with several roles (IVX-IMP-003, a projected phone): one unit, its streams told apart by media.role. Each binds
// only the role it names, and only if the part declared it and its client registered it.
int severalRoles() {
    Config c = Config::reference();
    for (const auto& [role, ours] : {std::pair{"Music", "media"}, {"Navigation", "navigation"}, {"Call", "call"}, {"System", "system"}})
        c.services[std::string("aa/") + role] = {"aa.service", ours, {"android-auto"}, role};
    c.services["mpd"] = {"mpd.service", "media", {"web-radio"}, ""};
    CHECK(c.validate().empty());
    auto wrong = c;
    wrong.services["aa"] = {"aa.service", "media", {}, ""};  // a unit's only part beside parts told apart
    CHECK(wrong.validate().find("two services") == 0);
    wrong = c;
    wrong.services["aa/Again"] = {"aa.service", "call", {}, "Call"};  // one media.role, two parts
    CHECK(wrong.validate().find("two services") == 0);

    Rig r(c);
    const ClientId host{100, "android-auto"}, other{200, "web-radio"};
    App music, call;
    music.id = call.id = host;
    music.reg = r.aud.registerService(host, "aa/Music");
    call.reg = r.aud.registerService(host, "aa/Call");
    CHECK(music.reg.reason == Reason::None && music.reg.role == "media" && call.reg.reason == Reason::None && call.reg.role == "call");
    CHECK(r.aud.registerService(host, "aa/Music").reason == Reason::InUse);   // each role once
    CHECK(r.aud.registerService(other, "aa/System").reason == Reason::UnknownStream);  // not its part
    auto both = c;
    both.services["aa/System"].clients.insert("web-radio");
    {   // one client speaks for a unit: another may not take a role of it while the first holds one
        Rig s(both);
        CHECK(s.aud.registerService(host, "aa/Music").reason == Reason::None);
        CHECK(s.aud.registerService(other, "aa/System").reason == Reason::InUse);
    }

    const auto named = [&](const std::string& role) {
        return r.sim.addStream({0, 900, "projection", role, "", true, 1.0, false, "aa.service"});
    };
    // Not in the order they were registered, and the waiting ones before the declared one: no binding by order passes.
    const auto k = named("Call"), m = named("Music"), alarm = named("Alarm"), none = named(""), n = named("Navigation");
    r.settle();
    CHECK(r.view(music)->node == m && r.view(call)->node == k);
    CHECK(r.snap.unbound.size() == 3);  // Navigation: declared, not registered; Alarm: not declared; none named
    for (const auto& u : r.snap.unbound) CHECK(u.muted && (u.node == n || u.node == alarm || u.node == none));
    const auto info = [&](const std::string& unit, const std::string& role) {
        StreamInfo i;
        i.unit = unit;
        i.mediaRole = role;
        return i;
    };
    CHECK(r.aud.undeclared(info("aa.service", "Alarm")) == std::optional<std::string>("Alarm"));
    CHECK(r.aud.undeclared(info("aa.service", "")) == std::optional<std::string>(""));
    CHECK(!r.aud.undeclared(info("aa.service", "Navigation")) && !r.aud.undeclared(info("mpd.service", "Alarm")) &&
          !r.aud.undeclared(info("", "Alarm")));

    // Registered late, the declared role takes its waiting stream.
    App nav;
    nav.id = host;
    nav.reg = r.aud.registerService(host, "aa/Navigation");
    r.settle();
    CHECK(nav.reg.reason == Reason::None && r.view(nav)->node == n && r.snap.unbound.size() == 2);

    // A unit's only part is as before: its stream binds whatever media.role it names.
    App radio;
    radio.id = other;
    radio.reg = r.aud.registerService(other, "mpd");
    const auto mpd = r.sim.addStream({0, 929, "Music Player Daemon", "Alarm", "", true, 1.0, false, "mpd.service"});
    r.settle();
    CHECK(r.view(radio)->node == mpd);
    std::puts("PASS a part's several roles: each binds the stream naming it; an undeclared role or none stays muted");
    return 0;
}

// The reference's call (IVX-IMP-003): it ducks music and the prompts, pauses Nina, and nothing ducks it; Nina waits,
// a second call is refused. System sounds duck nothing and are ducked by nothing.
int callRole() {
    Config c = Config::reference();
    c.registrations["dialer"] = "call";
    c.registrations["other-dialer"] = "call";
    c.registrations["tones"] = "system";
    CHECK(c.validate().empty());
    Rig r(c);
    App radio = r.app(100, "radio"), nav = r.app(200, "navigation"), phone = r.app(300, "dialer"),
        second = r.app(301, "other-dialer"), tones = r.app(400, "tones"), nina = r.app(500, "nina");
    const double full = 0.65;
    const Response m = r.ask(radio, FocusMode::Gain);
    r.settle();
    CHECK(near(r.eff(radio), full));
    const Response t = r.ask(tones, FocusMode::GainTransient, 2000);
    r.settle();
    CHECK(r.state(t.lease) == LeaseState::Active && near(r.eff(radio), full));  // a tone ducks nothing
    r.drop(tones, t);
    r.settle();

    // A call asks GAIN (renewed while it lasts): GAIN_TRANSIENT would turn its ducks into pauses, as for every role.
    const Response k = r.ask(phone, FocusMode::Gain);
    r.settle();
    CHECK(r.state(k.lease) == LeaseState::Active && r.state(m.lease) == LeaseState::Active);
    CHECK(near(r.eff(radio), full * 0.15) && near(r.eff(phone), full));
    const Response p = r.ask(nav, FocusMode::GainTransientMayDuck, 3000);
    r.settle();
    CHECK(r.state(p.lease) == LeaseState::Active && near(r.eff(nav), full * 0.4) && near(r.eff(phone), full));
    const Response t2 = r.ask(tones, FocusMode::GainTransient, 2000);
    r.settle();
    CHECK(r.state(t2.lease) == LeaseState::Active && near(r.eff(phone), full) && near(r.eff(tones), full));
    r.drop(nav, p);
    r.drop(tones, t2);
    r.settle();
    const Response s = r.ask(nina, FocusMode::GainTransientMayDuck, 3000);
    r.settle();
    CHECK(s.state == LeaseState::Delayed && near(r.eff(phone), full));  // Nina waits for the call
    const Response k2 = r.ask(second, FocusMode::Gain);
    r.settle();
    CHECK(k2.state == LeaseState::Denied && r.state(k.lease) == LeaseState::Active);  // one call at a time

    r.drop(phone, k);
    r.settle();
    r.settle();  // the waiting one is admitted, then its duck confirmed
    CHECK(r.state(s.lease) == LeaseState::Active && near(r.eff(radio), full * 0.15));  // then Nina, with her own duck
    {   // Nina speaking when a call comes: she is paused, not talked over.
        Rig q(c);
        App her = q.app(500, "nina"), dial = q.app(300, "dialer");
        const Response v = q.ask(her, FocusMode::GainTransientMayDuck, 3000);
        q.settle();
        CHECK(q.state(v.lease) == LeaseState::Active);
        q.ask(dial, FocusMode::Gain);
        q.settle();
        CHECK(q.state(v.lease) == LeaseState::Suspended);
    }
    std::puts("PASS the call: it ducks music and prompts and is ducked by none; Nina waits; one call; tones duck nothing");
    return 0;
}

}  // namespace

// Nina's sound_stop (the person: "stop the video", 2026-12-29): every lease of the media role ends for good, its holder
// told LOSS for the person's intent, and is not resumed; a call, guidance and her own voice stay as they were. With
// nothing of the media role, nothing ends. CONTROL: what does not play is not counted.
int endMediaByNina() {
    Rig r(withCall());
    App radio = r.app(100, "radio"), nav = r.app(200, "navigation"), nina = r.app(500, "nina"), phone = r.app(400, "phone");
    CHECK(r.aud.endMedia() == 0);  // nothing plays
    const Response m = r.ask(radio, FocusMode::Gain);
    r.settle();
    const Response g = r.ask(nav, FocusMode::GainTransientMayDuck, 5000);
    const Response c = r.ask(phone, FocusMode::GainTransient);
    const Response n = r.ask(nina, FocusMode::GainTransientMayDuck, 5000);
    r.sim.setRunning(radio.node, false);
    r.settle();
    const LeaseState before[] = {r.state(g.lease), r.state(c.lease), r.state(n.lease)};
    CHECK(r.state(m.lease) == LeaseState::Suspended || r.state(m.lease) == LeaseState::Active);
    CHECK(r.state(c.lease) != LeaseState::Revoked && r.state(n.lease) != LeaseState::Revoked);
    CHECK(r.aud.endMedia() == 1);
    r.settle();
    CHECK(r.state(m.lease) == LeaseState::Revoked);
    CHECK(r.last(m.lease)->notice == Notice::Loss && r.last(m.lease)->reason == Reason::UserIntent);
    CHECK(r.state(g.lease) == before[0] && r.state(c.lease) == before[1] && r.state(n.lease) == before[2]);
    r.drop(phone, c);
    r.settle();
    CHECK(r.state(m.lease) == LeaseState::Revoked && r.count(m.lease, Notice::Restored) == 0);  // not resumed after the call
    CHECK(r.aud.endMedia() == 0);
    {   // an Active one too, alone
        Rig q;
        App radio2 = q.app(100, "radio");
        const Response a = q.ask(radio2, FocusMode::Gain);
        q.settle();
        CHECK(q.state(a.lease) == LeaseState::Active && q.aud.endMedia() == 1);
        q.settle();
        CHECK(q.state(a.lease) == LeaseState::Revoked && q.muted(radio2));
    }
    std::puts("PASS Nina's sound_stop: the media role's leases end for good; a call, guidance and her voice untouched");
    return 0;
}

int main() {
    int failed = 0;
    for (auto test : {configuration, t01MediaStarts, grantAfterConfirmation, t02NinaTts, section7Example,
                      t04TwoDucks, t05VolumeWhileDucked, t03NavigationOverHerVoice, t06PauseDuringCall, t14ClaimedRole, t07SourceChange, t12OwnerDies, t13ExpiryAndRelease,
                      t15StaleAfterRestart, t33RapidRequests, failureAndTimeout, pauseBound, secondWriter,
                      backendRestart, bindingAndUnbound, controlAndContext, tokens,
                      units, systemPart, severalRoles, callRole, endMediaByNina})
        failed += test();
    if (failed) {
        std::fprintf(stderr, "%d test group(s) failed\n", failed);
        return 1;
    }
    std::puts("PASS IVX-AUD policy core: all groups");
    return 0;
}
