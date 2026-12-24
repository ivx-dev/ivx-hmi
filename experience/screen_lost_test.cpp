// EXP-T33: "L7 crash/restart": "Applied claims invalid; no blind input before new ack".
// The experience layer's half. The System UI is still one process with it, so in the car both go together today.
#include "Reference.h"

#include <cstdio>
#include <cstdlib>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::experience;

struct Rig {
    uint64_t now = 1000, requests = 0, layout = 0;
    Reference l8{[this] { return now; }};
    Projection p;
    std::vector<Decision> made;
    Rig() {
        l8.connect([this](const Decision& d) { if (d.status == DecisionStatus::Pending) made.push_back(d); }, [this](const Projection& q) { p = q; });
        RegistryInput in{1, {}};
        for (const std::string id : {"radio", "weather"}) in.features.push_back({id, 1, Eligibility::Eligible, Readiness::Ready, {}, {{id + ".full", "full"}}});
        l8.registry(in);
    }
    Decision ask(IntentKind kind, const std::string& target = {}) { return l8.submit({++requests, "encoder", kind, target, true, p.epoch, p.record}); }
    void apply(const Decision& d) { l8.feedback({d.decision, d.epoch, d.generation, Outcome::Applied, d.target, true, ++layout, {}}); }
    void open(const std::string& id) {
        ask(IntentKind::Select, id + ".full");
        apply(made.back());
        CHECK(p.applied == id + ".full" && p.appliedValid && p.dials == Dials::Card);
    }
    Decision home, her;
    void back() {  // the new one is told Home, and whether she is to be seen
        const auto before = made.size();
        l8.shown(true);
        CHECK(made.size() == before + 2);
        home = made[before];
        her = made.back();
        CHECK(home.kind == IntentKind::Home && her.kind == IntentKind::Persona && !her.personaVisible);
    }
    void nothing() {  // no hand is taken for anything
        const auto decisions = made.size();
        CHECK(p.dials == Dials::None && !p.appliedValid && p.activity.empty());
        for (const auto kind : {IntentKind::Next, IntentKind::Previous, IntentKind::Dock, IntentKind::Close, IntentKind::Home, IntentKind::Settings})
            CHECK(ask(kind).status == DecisionStatus::Denied);
        CHECK(ask(IntentKind::Select, "weather.full").status == DecisionStatus::Denied && made.size() == decisions);
    }
};

int main() {
    Rig r;
    r.open("weather");
    r.open("radio");
    r.l8.submit({++r.requests, "system", IntentKind::Persona, {}, false, r.p.epoch});  // the person makes her small
    const auto small = r.made.back();
    const auto running = r.p.activities;
    const auto record = r.p.record;
    r.ask(IntentKind::Next);  // it dies before it has shown this
    const auto unanswered = r.made.back();
    r.l8.shown(false);
    CHECK(!r.p.pending && r.p.record > record && r.p.activities == running);  // what plays is not stopped by a screen
    r.nothing();
    // Late words of the dead one, and a request made against what it showed.
    r.apply(unanswered);
    r.l8.feedback({small.decision, small.epoch, 0, Outcome::Applied, {}, false, ++r.layout, {}});
    CHECK(r.p.ignored == 2 && !r.p.pendingPersona);
    CHECK(!r.p.appliedValid && r.p.dials == Dials::None);
    CHECK(r.l8.submit({99, "launcher", IntentKind::Select, "radio.full", true, r.p.epoch, record}).reason == "the screen has changed");
    // Nina's tool shows a card meanwhile: a glyph for later.
    CHECK(r.l8.claim({"asked-1", 1, r.p.epoch, "weather", "tool", "asked", false}).status == DecisionStatus::Done);
    r.nothing();
    r.now += PersonsCardMs;
    r.l8.tick();
    r.nothing();
    // There again: it is told Home, and only its answer opens the way for a hand.
    r.back();
    CHECK(r.p.pending == r.home.decision && r.p.pendingPersona == r.her.decision);
    r.nothing();
    r.l8.feedback({r.home.decision, r.p.epoch, 0, Outcome::Failed, {}, true, 0, "no window"});
    r.nothing();
    r.back();  // once more
    r.nothing();
    r.l8.feedback({r.her.decision, r.p.epoch, 0, Outcome::Applied, {}, false, ++r.layout, {}});
    CHECK(!r.p.pendingPersona && !r.p.appliedPersona);
    r.nothing();  // she is not the screen
    r.apply(r.home);
    CHECK(r.p.appliedValid && r.p.applied.empty() && r.p.dials == Dials::Home && r.p.stack.size() == 2 && !r.p.stack[0].up && !r.p.stack[1].up);
    r.open("radio");
    // It came back before anybody missed it.
    r.back();
    r.nothing();
    r.apply(r.home);
    CHECK(r.p.dials == Dials::Home);
    // It dies while Home is shown: a finger on that Home is a finger on nothing.
    const auto at = r.p.record;
    r.l8.shown(false);
    r.back();
    r.apply(r.home);
    CHECK(r.l8.submit({98, "launcher", IntentKind::Select, "radio.full", true, r.p.epoch, at}).reason == "the screen has changed");
    std::puts("PASS EXP-T33 the screen's process dies: nothing counts as shown, and no hand is taken for anything before the new one has shown Home");
}
