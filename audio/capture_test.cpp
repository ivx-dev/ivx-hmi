// The microphone's leases (IVX-AUD 9) against a simulated microphone with a fake clock: AUD-T16, T17, T18, T21, T22, T23, and
// of T26 the start after a crash. No device, no sound and no telephone is behind any of it.
#include "Capture.h"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
#include <utility>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::audio;

struct Rig : Microphone, Clock {
    Millis t = 1000;
    std::set<RouteId> live;                  // what is really open
    std::map<RouteId, std::string> opening;  // told to, not done yet
    std::set<RouteId> closing;
    std::map<RouteId, std::string> whose;
    std::vector<CaptureEvent> events;
    Capture capture{{{{"nina", {Purpose::Wake, Purpose::Speech, Purpose::BargeIn}}, {"assistant", {Purpose::Speech}},
                      {"phone", {Purpose::Call}}, {"browser", {}}}, {}, false, 500},
                    *this, *this, [this](const CaptureEvent& e) { events.push_back(e); }};

    Millis now() const override { return t; }
    void open(RouteId r, const std::string& app) override { opening[r] = whose[r] = app; }
    void close(RouteId r) override { closing.insert(r); }
    void closeAll() override {}
    void opens() {
        const auto all = std::exchange(opening, {});
        for (const auto& [r, app] : all) { live.insert(r); capture.opened(r); }
    }
    void closes() {
        const auto all = std::exchange(closing, {});
        for (const auto r : all) { live.erase(r); opening.erase(r); capture.closed(r); }
    }
    bool hears(const std::string& app) const {
        for (const auto r : live) if (whose.at(r) == app) return true;
        return false;
    }
    explicit Rig(bool ready = true) {
        if (!ready) return;
        capture.allClosed();
        capture.device(true);
    }
    RouteId speech(const std::string& app) {
        capture.activated(app);
        const auto a = capture.request(app, Purpose::Speech);
        CHECK(a.route);
        return a.route;
    }
    Refusal no(const std::string& app, Purpose p, const std::string& call = {}) {
        const auto a = capture.request(app, p, call);
        CHECK(!a.route && a.why != Refusal::None);
        return a.why;
    }
};

static void given() {
    Rig r;
    CHECK(r.no("nina", Purpose::Speech) == Refusal::NotActivated);
    const auto route = r.speech("nina");
    CHECK(r.events.empty() && r.capture.state().hearing.empty());  // asked is not granted
    r.opens();
    CHECK(r.events.size() == 1 && r.events[0].what == CaptureEvent::Granted && r.events[0].route == route && r.capture.state().hearing.count("nina"));
    CHECK(r.capture.request("nina", Purpose::Speech).route == route && r.capture.request("nina", Purpose::Wake).route != route);
    r.capture.activated("assistant");
    CHECK(r.no("assistant", Purpose::Speech) == Refusal::InUse);
    r.capture.release("assistant", route);
    CHECK(r.closing.empty());  // not its own
    r.opens();
    r.capture.gone("nina");
    CHECK(r.no("assistant", Purpose::Speech) == Refusal::InUse && r.capture.state().hearing.count("nina"));  // not closed yet
    r.closes();
    CHECK(r.capture.state().hearing.empty() && r.capture.request("assistant", Purpose::Speech).route);
    r.t += 501;  // it does not open in time
    r.capture.tick();
    CHECK(r.events.back().what == CaptureEvent::Ended && r.events.back().why == Refusal::Failed);
    r.opens();  // and does then
    CHECK(!r.closing.empty());
    r.closes();
    CHECK(r.live.empty());
    std::puts("PASS a grant counts when the route is open; one assistant hears at a time; a process that is away hears nothing");
}

static void ring() {  // AUD-T16: "Ring during active and pending capture for each assistant separately, inject late grant"
    for (const std::string app : {"nina", "assistant"}) for (const bool active : {true, false}) {
        Rig r;
        r.speech(app);
        if (active) r.opens();
        r.capture.call(CallPhase::Ringing, "call-1");
        CHECK(r.events.back().what == CaptureEvent::Ended && r.events.back().why == Refusal::TakenByCall);
        const auto told = r.events.size();
        r.opens();  // the late grant: nobody is told of it, and it is closed
        CHECK(r.events.size() == told && !r.closing.empty());
        r.closes();
        CHECK(!r.hears(app) && r.capture.state().hearing.empty());
        r.capture.activated(app);
        CHECK(r.no(app, Purpose::Speech) == Refusal::InCall && r.no("phone", Purpose::Call, "call-1") == Refusal::NoCall && r.opening.empty());
    }
    // It opens when all is over and its route is forgotten.
    Rig r;
    const auto route = r.speech("nina");
    r.capture.call(CallPhase::Ringing, "call-1");
    r.capture.closed(route);
    r.closing.clear();
    r.opens();
    CHECK(r.closing.count(route) && r.events.back().what == CaptureEvent::Ended);
    std::puts("PASS AUD-T16 it rings: what is granted and what is asked for is taken, a late grant is fenced, no call hears yet");
}

static void over() {  // AUD-T17: "Neither assistant regains capture without fresh activation and authorization"
    for (const bool answered : {false, true}) {
        Rig r;
        r.speech("nina");
        r.opens();
        r.capture.call(CallPhase::Ringing, "call-1");
        r.closes();
        if (answered) {
            r.capture.call(CallPhase::Active, "call-1");
            CHECK(r.capture.request("phone", Purpose::Call, "call-1").route);
            r.opens();
            CHECK(r.hears("phone"));
        }
        r.capture.call(CallPhase::None);
        r.closes();
        r.opens();
        CHECK(r.live.empty() && r.capture.state().hearing.empty());
        CHECK(r.no("nina", Purpose::Speech) == Refusal::NotActivated && r.no("nina", Purpose::Wake) == Refusal::NotActivated && r.no("assistant", Purpose::Speech) == Refusal::NotActivated);
        CHECK(r.no("phone", Purpose::Call, "call-1") == Refusal::NoCall);
        r.speech("nina");
        r.opens();
        CHECK(r.hears("nina"));
    }
    std::puts("PASS AUD-T17 hung up, missed or declined: nobody hears again before the person turns to them anew");
}

static void answered() {  // AUD-T18: "Exclusive call capture only after verified release. Zero overlap."
    Rig r;
    r.speech("nina");
    r.opens();
    r.capture.call(CallPhase::Ringing, "call-1");
    r.capture.call(CallPhase::Active, "call-1");
    CHECK(r.no("phone", Purpose::Call, "call-0") == Refusal::NoCall);
    const auto call = r.capture.request("phone", Purpose::Call, "call-1").route;
    CHECK(call && r.opening.empty() && r.hears("nina"));  // hers has not closed
    r.t += 501;
    r.capture.tick();
    CHECK(r.opening.empty() && r.capture.state().stuck && r.capture.state().hearing == std::set<std::string>{"nina"});  // and that is said
    r.closes();
    CHECK(!r.capture.state().stuck && r.opening.size() == 1);
    r.opens();
    CHECK(r.hears("phone") && r.live.size() == 1 && r.no("nina", Purpose::Speech) == Refusal::InCall);
    // A second call while the first goes on: the first one's route is not the second one's.
    r.capture.call(CallPhase::Active, "call-2");
    CHECK(r.closing.count(call));
    const auto next = r.capture.request("phone", Purpose::Call, "call-2").route;
    CHECK(next && next != call && r.opening.empty());
    r.closes();
    r.opens();
    CHECK(r.live == std::set<RouteId>{next});
    std::puts("PASS AUD-T18 answered: the call hears when the others are known to have stopped, never beside them");
}

static void shut() {
    Rig r;  // AUD-T21: "Capture revoked and honest status"
    r.speech("nina");
    r.opens();
    r.capture.device(false);
    CHECK(r.events.back().why == Refusal::DeviceGone && !r.capture.state().device);
    r.capture.activated("nina");
    CHECK(r.no("nina", Purpose::Speech) == Refusal::NoDevice);
    r.closes();
    r.capture.device(true);
    CHECK(r.no("nina", Purpose::Speech) == Refusal::NotActivated && r.live.empty());
    std::puts("PASS AUD-T21 the microphone is unplugged: taken, said, and not given back by itself");

    Rig m;  // AUD-T22: "All affected capture blocked"
    m.capture.call(CallPhase::Active, "call-1");
    CHECK(m.capture.request("phone", Purpose::Call, "call-1").route);
    m.opens();
    m.capture.mute(true);
    m.closes();
    CHECK(m.live.empty() && m.capture.state().muted && m.no("phone", Purpose::Call, "call-1") == Refusal::Muted);
    m.capture.call(CallPhase::None);
    m.capture.activated("nina");
    m.capture.mute(false);
    CHECK(m.live.empty() && m.opening.empty() && m.no("nina", Purpose::Speech) == Refusal::NotActivated);  // turned to while it was off
    std::puts("PASS AUD-T22 the person's switch: nobody hears, a call neither, and nobody is let in when it is on again");

    Rig w;  // AUD-T23: "Denied by default"
    for (const std::string app : {"browser", "somebody"}) {
        w.capture.activated(app);
        for (const auto p : {Purpose::Wake, Purpose::Speech, Purpose::BargeIn, Purpose::Call, Purpose::Recording}) w.no(app, p, "call-1");
    }
    w.capture.activated("nina");
    CHECK(w.no("nina", Purpose::Recording) == Refusal::NotAllowed && w.no("nina", Purpose::BargeIn) == Refusal::NotAllowed && w.opening.empty());
    std::puts("PASS AUD-T23 a page or an unknown program asks for the microphone: refused, and no route is opened");

    Rig a(false);  // of AUD-T26: "Conservative capture state"
    a.capture.device(true);
    a.capture.activated("nina");
    CHECK(a.no("nina", Purpose::Speech) == Refusal::NotReady);
    a.capture.allClosed();
    CHECK(a.capture.request("nina", Purpose::Speech).route);
    std::puts("PASS after a start nothing is given before what an earlier process left open is closed (part of AUD-T26)");
}

static void standing() {  // AUD-T17 and T22 for the one that hears for its name: "without fresh activation"
    const auto rules = CaptureConfig{{{"nina", {Purpose::Wake, Purpose::Speech}}}, {"nina"}, false, 500};
    struct Mic : Microphone {
        int closedAll = 0;
        void open(RouteId, const std::string&) override {}
        void close(RouteId) override {}
        void closeAll() override { ++closedAll; }
    };
    Rig clock(false);
    Mic mic;
    const auto life = [&](std::optional<Capture::Kept> kept) {
        auto c = std::make_unique<Capture>(rules, mic, clock, Capture::Sink(), kept);
        c->allClosed();
        c->device(true);
        return c;
    };
    const auto why = [](Capture& c) { return c.request("nina", Purpose::Wake).why; };
    const auto said = [](Capture& c) { return c.request("nina", Purpose::Speech).why; };
    const auto kept = [](const Capture& c) { return c.kept(); };
    auto c = life({});
    CHECK(why(*c) == Refusal::None);  // a car that has just started hears her name
    c->gone("nina");
    CHECK(why(*c) == Refusal::None);  // and hers is a start like another
    {  // a mute: turned to, whoever restarts meanwhile
        c->mute(true);
        CHECK(c->activated("nina") == Refusal::Muted);
        c->mute(false);
        CHECK(why(*c) == Refusal::NotActivated);
        c->gone("nina");
        CHECK(why(*c) == Refusal::NotActivated);  // her restart is no way round it
        c = life(kept(*c));
        CHECK(why(*c) == Refusal::NotActivated);  // nor is the service's
        CHECK(c->activated("nobody") == Refusal::UnknownApp && c->activated("nina") == Refusal::None && why(*c) == Refusal::None);
    }
    // A call that is over (IVX-EXP 10.1, line 5): her name again, without being turned to; what is said to her only once turned to.
    for (const bool restart : {false, true}) {
        c = life({});
        c->call(CallPhase::Ringing, "a");
        CHECK(why(*c) == Refusal::InCall && c->activated("nina") == Refusal::InCall);
        c->call(CallPhase::None);
        if (restart) { c->gone("nina"); c = life(kept(*c)); }
        CHECK(why(*c) == Refusal::None && said(*c) == Refusal::NotActivated);
        CHECK(c->activated("nina") == Refusal::None && said(*c) == Refusal::None);
    }
    // A mute before or during the call stays: the call's end gives back nothing that the mute took.
    for (const bool during : {false, true}) {
        c = life({});
        if (!during) c->mute(true);
        c->call(CallPhase::Ringing, "a");
        if (during) c->mute(true);
        c->call(CallPhase::None);
        c->mute(false);
        CHECK(why(*c) == Refusal::NotActivated);
    }
    c = life({});
    c->call(CallPhase::Active, "a");
    c->device(false);
    c->device(true);
    c->call(CallPhase::None);
    CHECK(why(*c) == Refusal::NotActivated);  // unplugged during it: as after any unplugging
    // The service restarted in the middle of a call: nothing says that it is over, so her ear stays shut.
    c = life({});
    c->call(CallPhase::Active, "a");
    c = life(kept(*c));
    CHECK(why(*c) == Refusal::NotActivated);
    // The teller gone, and nobody has said the call is over.
    c = life({});
    c->call(CallPhase::Active, "a");
    c->call(CallPhase::None, "", false);
    CHECK(why(*c) == Refusal::NotActivated);
    // She is told that it is over, and only then; never when a mute or a lost teller holds her.
    std::vector<CaptureEvent> told;
    Capture her(rules, mic, clock, [&](const CaptureEvent& e) { if (e.what == CaptureEvent::CallOver) told.push_back(e); });
    her.allClosed();
    her.device(true);
    her.call(CallPhase::Ringing, "a");
    her.call(CallPhase::Active, "a");
    CHECK(told.empty());
    her.call(CallPhase::None);
    CHECK(told.size() == 1 && told[0].app == "nina");
    her.call(CallPhase::Ringing, "b");
    her.call(CallPhase::None, "", false);
    her.call(CallPhase::Ringing, "c");
    her.call(CallPhase::None);
    CHECK(told.size() == 1);
    c->activated("nina");
    c->mute(true);
    c = life(kept(*c));
    CHECK(why(*c) == Refusal::Muted);
    c = life(Capture::Kept{true, {"nina"}});
    c->mute(false);
    CHECK(why(*c) == Refusal::NotActivated);
    c->device(false);
    CHECK(c->activated("nina") == Refusal::NoDevice);
    std::puts("PASS her standing ear: from the start, after a call her name again, after a mute only when turned to, whoever restarts meanwhile");

    Rig r;
    const auto route = r.speech("nina");
    r.opens();
    r.capture.lost();
    CHECK(r.events.back().what == CaptureEvent::Ended && r.events.back().route == route && r.events.back().why == Refusal::Failed);
    CHECK(r.capture.state().hearing.empty() && r.no("nina", Purpose::Speech) == Refusal::NotReady);
    r.capture.device(true);
    CHECK(r.no("nina", Purpose::Speech) == Refusal::NotReady);
    r.capture.allClosed();
    CHECK(r.capture.request("nina", Purpose::Speech).route != route);  // nobody took it from her: she may ask as she is
    std::puts("PASS the sound's services restart: every route is over, and she may ask again");
}

static void any() {
    std::mt19937 random(9);
    const auto n = [&](int below) { return int(random() % unsigned(below)); };
    Rig r;
    CallPhase phase = CallPhase::None;
    int calls = 0, heard = 0, called = 0;
    bool muted = false, device = true;
    for (int i = 0; i < 300000; ++i) {
        const std::string app = n(2) ? "nina" : "assistant", id = "call-" + std::to_string(calls);
        switch (n(12)) {
        case 0: r.capture.activated(app); break;
        case 1: case 2: r.capture.request(app, n(3) ? Purpose::Speech : Purpose::Wake); break;
        case 3: r.capture.request("phone", Purpose::Call, n(4) ? id : "call-0"); break;
        case 4: r.opens(); break;
        case 5: case 6: r.closes(); break;
        case 7: if (n(4) == 0) { phase = phase == CallPhase::None ? CallPhase::Ringing : phase == CallPhase::Ringing && n(2) ? CallPhase::Active : CallPhase::None;
                    if (phase == CallPhase::Ringing) ++calls;
                    r.capture.call(phase, phase == CallPhase::None ? "" : "call-" + std::to_string(calls)); } break;
        case 8: if (n(8) == 0) r.capture.mute(muted = !muted); break;
        case 9: if (n(8) == 0) r.capture.device(device = !device); break;
        case 10: if (n(6) == 0) r.capture.gone(app); break;
        default: r.t += Millis(n(200)); r.capture.tick();
        }
        // Whoever really hears is on the sign, and all that is not to be heard any more has been told to close.
        std::set<std::string> apps;
        for (const auto route : r.live) {
            apps.insert(r.whose[route]);
            CHECK(r.capture.state().hearing.count(r.whose[route]));
            const bool phone = r.whose[route] == "phone";
            CHECK(r.closing.count(route) || (!muted && device && phase == (phone ? CallPhase::Active : CallPhase::None)));
        }
        CHECK(apps.size() <= 1);  // never two at once, in the change from one to the other neither
        heard += !apps.empty() && !apps.count("phone");
        called += apps.count("phone") != 0;
    }
    CHECK(heard > 1000 && called > 1000);
    std::puts("PASS 300000 things in any order: never two hear at once, and who hears is said");
}

int main() {
    given();
    ring();
    over();
    answered();
    shut();
    standing();
    any();
}
