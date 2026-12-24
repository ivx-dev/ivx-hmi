// The record of the open cards: IVX-HMI 20.5, 20.6, 20.8 and the lines of 20.12 that need no screen.
#include "Recorder.h"
#include "Reference.h"

#include <cstdio>
#include <random>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::experience;
using Cards = std::vector<std::string>;

static Feature plugin(const std::string& id, uint64_t gen = 1, Eligibility e = Eligibility::Eligible) {
    return {id, gen, e, Readiness::Ready, {}, {{id + ".full", "full"}, {id + ".card", "card"}}};
}

struct Rig {
    uint64_t now = 1000, requests = 0, registry = 0;
    Recorder<Reference> l8{[this] { return now; }};
    Projection p;
    std::vector<Decision> made;
    bool answers = true;  // L7 applies each decision at once

    explicit Rig(const Cards& ids = {"radio", "weather", "feeds"}) {
        l8.connect([this](const Decision& d) { made.push_back(d); }, [this](const Projection& q) { p = q; });
        have(ids);
    }
    void have(const Cards& ids) {
        RegistryInput in{++registry, {}};
        for (const auto& id : ids) in.features.push_back(plugin(id));
        l8.registry(in);
        settle();
    }
    void apply(const Decision& d) { l8.feedback({d.decision, d.epoch, d.generation, Outcome::Applied, d.target, true, 1, {}}); }
    void settle() {
        if (answers && p.pending) for (size_t i = made.size(); i--;) if (made[i].decision == *p.pending) return apply(made[i]);
    }
    Decision ask(IntentKind kind, const std::string& target = {}, const std::string& origin = "launcher", std::optional<uint64_t> record = {}) {
        const auto d = l8.submit({++requests, origin, kind, target, true, p.epoch, record ? record : std::optional<uint64_t>(p.record)});
        settle();
        return d;
    }
    Decision open(const std::string& id, const std::string& origin = "launcher") { return ask(IntentKind::Select, id + ".full", origin); }
    Decision claim(const std::string& feature, uint64_t number = 1, const std::string& id = {}, bool ended = false) {
        const auto d = l8.claim({id.empty() ? feature : id, number, p.epoch, feature, "tool", "asked", ended});
        settle();
        return d;
    }
    void wait(uint64_t ms) {  // as the System UI does it
        for (const auto end = now + ms; now < end;) {
            now += 1000;
            l8.tick();
            settle();
        }
    }
    std::string up() const {
        for (const auto& c : p.stack) if (c.up) return c.feature;
        return "";
    }
    Cards stack() const {
        Cards ids;
        for (const auto& c : p.stack) ids.push_back(c.feature);
        return ids;
    }
};

static void opened() {
    Rig r;
    CHECK(r.up().empty() && r.stack().empty());
    r.open("radio");
    CHECK(r.up() == "radio" && !r.p.stack[0].nina);
    r.open("weather");
    CHECK(r.up() == "weather" && (r.stack() == Cards{"weather", "radio"}));
    r.open("radio", "glyph");
    CHECK(r.up() == "radio" && (r.stack() == Cards{"weather", "radio"}));
    r.ask(IntentKind::Home);
    CHECK(r.up().empty() && r.stack().size() == 2);
    r.open("radio");
    r.ask(IntentKind::Dock);
    CHECK(r.up().empty() && r.stack().size() == 2);
    CHECK(r.ask(IntentKind::Dock).status == DecisionStatus::Denied);
    // Close: what is up, and Home shows; a docked one, and what is up stays up.
    r.open("radio");
    r.ask(IntentKind::Close);
    CHECK(r.up().empty() && r.stack() == Cards{"weather"} && r.p.activities.size() == 2);
    r.open("radio");
    CHECK(r.ask(IntentKind::Close, "weather.full").status == DecisionStatus::Done);
    CHECK(r.up() == "radio" && r.stack() == Cards{"radio"});
    CHECK(r.ask(IntentKind::Close, "weather.full").status == DecisionStatus::Denied);
    std::puts("PASS opened, switched by a glyph, docked, closed: nothing comes forward and nothing is stopped");
}

static void turned() {
    Rig r;
    CHECK(r.ask(IntentKind::Next, {}, "encoder").status == DecisionStatus::Denied);
    r.open("weather");
    r.open("radio");
    r.ask(IntentKind::Next, {}, "encoder");
    CHECK(r.up() == "weather");
    r.ask(IntentKind::Next, {}, "encoder");
    CHECK(r.up().empty() && r.stack().size() == 2);
    r.ask(IntentKind::Next, {}, "encoder");
    CHECK(r.up() == "radio");
    r.ask(IntentKind::Previous, {}, "encoder");
    CHECK(r.up().empty());
    r.ask(IntentKind::Previous, {}, "encoder");
    CHECK(r.up() == "weather");
    r.open("radio");
    r.answers = false;  // two quick turns, before L7 has shown the first
    r.ask(IntentKind::Next, {}, "encoder");
    r.ask(IntentKind::Next, {}, "encoder");
    r.answers = true;
    r.settle();
    CHECK(r.up().empty());
    std::puts("PASS turned: card by card, then Home; two quick turns are two steps");
}

static void dials() {
    Rig r;
    CHECK(r.p.dials == Dials::Home);
    r.open("radio");
    CHECK(r.p.dials == Dials::Card);
    r.l8.call(true);
    CHECK(r.p.dials == Dials::None);
    r.l8.call(false);
    CHECK(r.p.dials == Dials::Card);
    r.ask(IntentKind::Settings);
    CHECK(r.p.dials == Dials::Settings);
    r.ask(IntentKind::Close);
    CHECK(r.p.dials == Dials::Card && r.up() == "radio");
    r.ask(IntentKind::Dock);
    CHECK(r.p.dials == Dials::Home);
    std::puts("PASS dials: what they are for follows what is up; in a call they are for nothing");
}

static void timed() {
    Rig r;
    r.open("weather");
    r.wait(NinasCardMs + 5000);
    CHECK(r.up() == "weather");
    r.wait(PersonsCardMs - NinasCardMs - 5000);
    CHECK(r.up().empty() && r.stack() == Cards{"weather"});
    r.wait(AnswersGlyphMs - 1000);
    CHECK(r.stack() == Cards{"weather"});
    r.wait(1000);
    CHECK(r.stack().empty());
    // Used: its time starts anew. Another card's use is not this one's.
    r.open("weather");
    r.wait(PersonsCardMs - 1000);
    r.l8.use("weather");
    r.wait(PersonsCardMs - 1000);
    CHECK(r.up() == "weather");
    r.l8.use("radio");
    r.wait(1000);
    CHECK(r.up().empty());
    // L7 cannot show Home: the card stays, and it is not asked each second.
    r.open("weather");
    r.answers = false;
    r.wait(PersonsCardMs);
    const auto d = r.made.back();
    CHECK(d.kind == IntentKind::Home && r.p.pending == d.decision);
    r.l8.feedback({d.decision, d.epoch, 0, Outcome::Failed, {}, true, 1, "no Home"});
    const auto made = r.made.size();
    r.wait(PersonsCardMs - 1000);
    CHECK(r.up() == "weather" && r.made.size() == made);
    r.wait(1000);
    CHECK(r.made.size() == made + 1);
    std::puts("PASS 90 s, 180 s, ten minutes; use starts the time anew; a Home that fails is not pressed");
}

static void claimed() {  // 20.12 line 3
    Rig r;
    r.open("weather");
    r.l8.active("radio", true);
    r.claim("radio");
    CHECK(r.up() == "radio" && r.p.stack[0].nina && (r.stack() == Cards{"radio", "weather"}));
    r.wait(NinasCardMs - 1000);
    CHECK(r.up() == "radio");
    r.wait(1000);
    CHECK(r.up().empty() && r.stack().size() == 2);
    r.wait(AnswersGlyphMs - NinasCardMs);
    CHECK(r.stack() == Cards{"radio"});  // the weather was last up when the radio came
    r.wait(2 * AnswersGlyphMs);
    CHECK(r.stack() == Cards{"radio"});
    r.l8.active("radio", std::nullopt);  // its process starts anew: it waits
    r.wait(AnswersGlyphMs);
    CHECK(r.stack() == Cards{"radio"});
    r.l8.active("radio", false);
    CHECK(r.stack().empty());
    // Stopped on its own card: that stays while it is up, and leaves no glyph.
    r.l8.active("radio", true);
    r.open("radio");
    r.l8.active("radio", false);
    CHECK(r.up() == "radio");
    r.ask(IntentKind::Home);
    CHECK(r.stack().empty());
    // Of the one that is up: its time anew. Of a docked one: up, and the newest.
    r.open("radio");
    r.open("weather");
    r.claim("radio", 2);
    CHECK(r.up() == "radio" && r.stack()[0] == "radio");
    r.wait(NinasCardMs - 1000);
    CHECK(r.claim("radio", 3).status == DecisionStatus::Done);
    r.wait(NinasCardMs - 1000);
    CHECK(r.up() == "radio");
    // A glyph switches; it is still hers, with her time.
    r.ask(IntentKind::Home);
    r.open("radio", "glyph");
    r.wait(NinasCardMs);
    CHECK(r.up().empty());
    // The person opens her card that is up: it is theirs from then on, with their time. Its glyph leaves it hers.
    r.claim("radio", 4);
    CHECK(r.open("radio", "glyph").status == DecisionStatus::Denied && r.p.stack[0].nina);
    const auto record = r.p.record;
    CHECK(r.open("radio").reason == "already applied" && !r.p.stack[0].nina && r.p.record == record + 1);
    r.wait(PersonsCardMs - 1000);
    CHECK(r.up() == "radio");
    r.wait(1000);
    CHECK(r.up().empty());
    r.claim("radio", 5);  // the same with Home asked for and not shown yet
    r.answers = false;
    r.ask(IntentKind::Home);
    r.answers = true;
    r.open("radio");
    CHECK(r.up() == "radio" && !r.p.stack[0].nina);
    std::puts("PASS her claim: up, 90 s, a glyph while it goes on; an ended thing leaves none");
}

static void refused() {  // line 5
    Rig r;
    r.open("weather");
    const auto old = r.p.record;
    r.open("radio");
    CHECK(r.p.record > old);
    for (const auto kind : {IntentKind::Home, IntentKind::Close, IntentKind::Next, IntentKind::Settings})
        CHECK(r.ask(kind, {}, "launcher", old).status == DecisionStatus::Denied && r.up() == "radio");
    CHECK(r.ask(IntentKind::Select, "weather.full", "glyph", old).status == DecisionStatus::Denied && r.up() == "radio");
    // Claims: a lower number, the same again, and an ended id.
    r.claim("weather", 5, "a");
    CHECK(r.up() == "weather");
    r.ask(IntentKind::Home);
    CHECK(r.claim("weather", 4, "a").status == DecisionStatus::Denied && r.claim("weather", 5, "a").status == DecisionStatus::Denied);
    CHECK(r.up().empty());
    CHECK(r.claim("weather", 5, "a", true).status == DecisionStatus::Done && r.up().empty());
    CHECK(r.claim("weather", 9, "a").status == DecisionStatus::Denied && r.up().empty());
    CHECK(r.claim("nobody").status == DecisionStatus::Denied && r.up().empty());
    // A claim made for the Experience before this one.
    Rig next;
    CHECK(next.stack().empty());
    CHECK(next.l8.claim({"b", 1, r.p.epoch, "radio", "", "", false}).status == DecisionStatus::Denied);
    // A late answer of L7.
    r.answers = false;
    const auto late = r.open("radio");
    const auto now = r.open("weather");
    r.apply(late);
    CHECK(r.up().empty());
    r.apply(now);
    CHECK(r.up() == "weather");
    std::puts("PASS refused: an old record, an old or ended claim, one from before a restart, a late answer");
}

static void first() {  // a call and settings; lines 9 and 10
    Rig r;
    r.open("weather");
    r.l8.call(true);
    CHECK(r.claim("radio").status == DecisionStatus::Done);
    CHECK(r.up() == "weather" && (r.stack() == Cards{"radio", "weather"}));
    r.l8.call(false);
    CHECK(r.up() == "weather");
    r.ask(IntentKind::Settings, "weather");
    CHECK(r.made.back().section == "weather" && r.p.settings && r.up().empty() && r.stack().size() == 2);
    r.ask(IntentKind::Settings, "radio");
    r.claim("feeds");
    CHECK(r.p.settings && r.up().empty() && r.stack().size() == 3);
    r.wait(PersonsCardMs);
    CHECK(r.p.settings);
    r.ask(IntentKind::Close);
    CHECK(!r.p.settings && r.up() == "weather");
    r.ask(IntentKind::Home);
    r.ask(IntentKind::Settings);
    r.ask(IntentKind::Close);
    CHECK(!r.p.settings && r.up().empty());
    r.answers = false;  // asked for, not shown yet: they come first already
    const auto d = r.ask(IntentKind::Settings);
    r.claim("radio", 2);
    CHECK(r.p.pending == d.decision);
    CHECK(!r.p.text);
    for (const auto car : {Car::Parked, Car::Ready, Car::Driving, Car::Unknown}) {
        r.l8.car(car);
        CHECK(r.p.car == car && r.p.text == (car == Car::Parked));
    }
    std::puts("PASS a call and settings come first; text only when parked");
}

static void five() {  // line 8, and plugins that go
    Rig r({"a", "b", "c", "d", "e"});
    for (const auto* id : {"a", "b", "c", "d"}) { r.open(id); r.now += 1000; }
    r.open("a", "glyph");
    r.now += 1000;
    r.open("e");
    CHECK((r.stack() == Cards{"e", "d", "c", "a"}) && r.up() == "e");  // b was up longest ago
    {   // up all the while that others were docked by a call
        Rig q({"a", "b", "c", "d", "e"});
        q.open("a");
        q.l8.call(true);
        for (const auto* id : {"b", "c", "d"}) { q.now += 1000; q.claim(id); }
        q.l8.call(false);
        q.now += 1000;
        q.open("e");
        CHECK((q.stack() == Cards{"e", "d", "c", "a"}));
    }
    r.have({"a", "c", "e"});
    CHECK((r.stack() == Cards{"e", "c", "a"}) && r.up() == "e");
    r.have({"a", "c"});
    CHECK((r.stack() == Cards{"c", "a"}) && r.up().empty() && r.p.appliedValid);
    r.l8.registry({++r.registry, {plugin("a", 1, Eligibility::Disabled), plugin("c", 2, Eligibility::Failed)}});
    CHECK(r.stack().empty());
    std::puts("PASS a fifth pushes out the one up longest ago; what is removed, off or given up leaves");
}

static void any() {  // any order of anything
    std::mt19937 random(7);
    const Cards ids{"a", "b", "c", "d", "e", "f"};
    Rig r(ids);
    uint64_t number = 0;
    auto before = r.p;
    for (int i = 0; i < 200000; ++i) {
        const auto& id = ids[random() % ids.size()];
        r.answers = random() % 4;
        switch (random() % 14) {
        case 0: case 1: r.open(id, random() % 2 ? "launcher" : "glyph"); break;
        case 2: r.ask(IntentKind::Home); break;
        case 3: r.ask(IntentKind::Next, {}, "encoder"); break;
        case 4: r.ask(IntentKind::Previous, {}, "encoder"); break;
        case 5: r.ask(IntentKind::Close, random() % 2 ? "" : id + ".full"); break;
        case 6: if (random() % 4 == 0) r.ask(IntentKind::Settings, random() % 2 ? "" : id); break;
        case 7: case 8: r.claim(id, ++number, "her"); break;
        case 9: r.l8.active(id, random() % 3 ? std::optional<bool>(random() % 2) : std::nullopt); break;
        case 10: r.wait(1000 * (random() % 200)); break;
        case 11: r.l8.call(random() % 3 == 0); break;
        case 12: if (random() % 8 == 0) r.have(random() % 2 ? ids : Cards{ids.begin(), ids.begin() + 3}); break;
        case 13: r.settle(); break;
        }
        const auto& p = r.p;
        int up = 0;
        for (size_t a = 0; a < p.stack.size(); ++a) {
            up += p.stack[a].up;
            if (p.stack[a].up && p.appliedValid) CHECK(p.applied == p.stack[a].presentation);
            for (size_t b = 0; b < a; ++b) CHECK(p.stack[a].feature != p.stack[b].feature);
        }
        CHECK(p.stack.size() <= Glyphs && up <= 1);
        if (p.appliedValid) CHECK(up == (!p.applied.empty() && !p.settings));
        CHECK((p.record != before.record) == !(p.stack == before.stack && p.settings == before.settings) || p.record > before.record + 1);
        CHECK(p.record >= before.record);
        before = p;
    }
    std::puts("PASS 200000 things in any order: at most four, at most one up, and it is what L7 shows");
}

#define RUN(f) Recorder<Reference>::of(#f), f()

int main() {
    RUN(opened);
    RUN(turned);
    RUN(dials);
    RUN(timed);
    RUN(claimed);
    RUN(refused);
    RUN(first);
    RUN(five);
    RUN(any);
}
