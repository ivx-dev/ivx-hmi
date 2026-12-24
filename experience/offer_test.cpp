// IVX-PLT-002 4: "L7 SHALL join view data and L8 decision regardless of arrival order. Display actionable content only when the
// unexpired decision matches presentation ID, initiator session, activity, profile, policy epoch and authorized content revision."
// The rule alone; PLT-COM-T03 with a window and a Presenter's process: tests/dial/main.cpp --presenter.
#include "Offer.h"

#include <cstdio>
#include <cstdlib>
#include <random>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::experience;

struct Rig {
    uint64_t now = 1000, number = 0, line = 0;
    Offer offer{[this] { return now; }};
    Rig() {
        offer.profile("ada");
        offer.policy(3);
        line = offer.connected();
    }
    Subject of(uint64_t revision = 1) const { return {line, "where", "s1", "trip", "ada", 3, revision}; }
    static View seen(Subject of, std::vector<std::string> ids = {"home", "lake"}) {
        View v{std::move(of), "Where to?", {}};
        for (auto& id : ids) v.options.push_back({id, id});
        return v;
    }
    Decided so(Subject of, std::vector<std::string> ids = {"home", "lake"}) { return {std::move(of), ++number, "c" + std::to_string(number), 7, now + 100, std::move(ids)}; }
    bool there() { return offer.face(); }
};

static void either_first() {
    for (const bool viewFirst : {true, false}) {
        Rig r;
        const auto v = Rig::seen(r.of());
        const auto d = r.so(r.of());
        CHECK(viewFirst ? r.offer.view(v) : r.offer.decided(d));
        CHECK(!r.there() && !r.offer.press(0, "home", By::Touch) && !r.offer.press(1, "home", By::Touch));
        CHECK(viewFirst ? r.offer.decided(d) : r.offer.view(v));
        CHECK(r.there());
        const auto painted = r.offer.face()->painted;
        CHECK(r.offer.face()->painted == painted && !r.offer.press(painted, "moon", By::Touch));
        const auto pick = r.offer.press(painted, "lake", By::Voice);
        CHECK(pick && pick->choice == d.choice && pick->option == "lake" && pick->epoch == 7 && pick->by == By::Voice);
        CHECK(!r.there() && !r.offer.press(painted, "lake", By::Voice));  // once
    }
    std::puts("PASS the view first or the decision first: a face only with both, and one pick of it");
}

static void only_the_same() {
    const auto other = [](int what, Subject s) {
        switch (what) {
        case 0: s.presentation = "who"; break;
        case 1: s.session = "s0"; break;
        case 2: s.activity = "call"; break;
        case 3: s.profile = "ben"; break;
        case 4: s.policy = 2; break;
        case 5: ++s.revision; break;
        default: --s.line;
        }
        return s;
    };
    for (int what = 0; what < 7; ++what) {
        Rig a, b;
        CHECK(a.offer.view(Rig::seen(a.of())));
        a.offer.decided(a.so(other(what, a.of())));
        CHECK(!a.there());
        CHECK(b.offer.decided(b.so(b.of())));
        b.offer.view(Rig::seen(other(what, b.of())));
        CHECK(!b.there());
    }
    // Both say the same, and it is not what the car has now: another person, an old policy, the connection before.
    for (const int what : {3, 4, 6}) {
        Rig r;
        const auto s = other(what, r.of());
        CHECK(!r.offer.view(Rig::seen(s)) && !r.offer.decided(r.so(s)) && !r.there());
    }
    for (const std::vector<std::string>& ids : {std::vector<std::string>{"home"}, {"lake", "home"}, {"home", "lake", "moon"}, {}}) {
        Rig r;
        CHECK(r.offer.view(Rig::seen(r.of(), ids)) && r.offer.decided(r.so(r.of())) && !r.there());
    }
    std::puts("PASS a decision about another presentation, session, activity, person, policy, revision or connection, or of other options, shows nothing");
}

static void changes() {
    Rig r;
    CHECK(r.offer.view(Rig::seen(r.of())) && r.offer.decided(r.so(r.of())) && r.there());
    const auto first = r.offer.face()->painted;
    CHECK(r.offer.view(Rig::seen(r.of(2), {"home", "work"})) && !r.there());  // the options changed: nothing until it is decided anew
    CHECK(!r.offer.view(Rig::seen(r.of(1))) && !r.offer.view(Rig::seen(r.of(2))) && !r.there());
    CHECK(r.offer.decided(r.so(r.of(2), {"home", "work"})) && r.there());
    CHECK(!r.offer.press(first, "home", By::Touch) && r.there());  // a press on the one before, though that had the option too
    auto late = r.so(r.of(2), {"home", "work"});
    late.number = 1;
    late.until = r.now + 100000;
    CHECK(!r.offer.decided(late));
    const auto second = r.offer.face()->painted;
    r.now += 100;
    CHECK(!r.there() && !r.offer.press(second, "home", By::Touch));
    CHECK(r.offer.decided(r.so(r.of(2), {"home", "work"})) && r.there() && r.offer.face()->painted != second);
    r.offer.revoked("another");
    CHECK(r.there());
    r.offer.revoked("c" + std::to_string(r.number));
    CHECK(!r.there());
    std::puts("PASS changed options, an old press, an old decision, the end of its time, a revocation: each takes the face away until it is decided anew");
}

static void gone() {
    for (int what = 0; what < 4; ++what) {
        Rig r;
        const auto v = Rig::seen(r.of());
        CHECK(r.offer.view(v) && r.offer.decided(r.so(r.of())) && r.there());
        const auto painted = r.offer.face()->painted;
        const auto pending = r.so(r.of());  // made before, and on its way
        if (what == 0) r.offer.lost();
        if (what == 1) r.line = r.offer.connected();
        if (what == 2) { r.offer.profile("ben"); r.offer.profile("ada"); }
        if (what == 3) { r.offer.policy(4); r.offer.policy(3); }
        CHECK(!r.there() && !r.offer.press(painted, "home", By::Touch));
        if (what < 2) {
            CHECK(!r.offer.decided(pending) && !r.offer.view(v));  // late words of the connection before
            r.line = r.offer.connected();
            CHECK(r.offer.view(Rig::seen(r.of())) && !r.there());  // its snapshot alone is not enough
            CHECK(r.offer.decided(r.so(r.of())) && r.there() && r.offer.face()->painted != painted);
            CHECK(!r.offer.press(painted, "home", By::Touch) && r.there());  // nothing is pressed again for the person
        }
    }
    std::puts("PASS the Presenter lost or there again, another person, another policy: nothing is shown of before, and no press of before counts");
}

static void any() {
    std::mt19937 random(3);
    const auto n = [&](int below) { return int(random() % unsigned(below)); };
    Rig r;
    std::string who = "ada";
    std::optional<View> view;  // what the join must know: the last that was taken of each
    std::optional<Decided> decided;
    size_t shown = 0, picked = 0;
    for (int i = 0; i < 300000; ++i) {
        auto s = r.of(uint64_t(1 + n(4)));
        s.profile = who;
        if (n(12) == 0) s.activity = "call";
        if (n(20) == 0) --s.line;
        const std::vector<std::string> ids = n(6) ? std::vector<std::string>{"home", "lake"} : std::vector<std::string>{"home"};
        switch (n(9)) {
        case 0: case 1: case 2: { const auto v = Rig::seen(s, ids); if (r.offer.view(v)) view = v; break; }
        case 3: case 4: case 5: { auto d = r.so(s, ids); if (n(9) == 0) d.number = 1 + uint64_t(n(int(r.number))) / 2; if (r.offer.decided(d)) decided = d; break; }
        case 6: r.now += uint64_t(n(40)); break;
        case 7:
            if (n(4)) break;
            if (n(2)) r.line = r.offer.connected();
            else r.offer.profile(who = who == "ada" ? "ben" : "ada");
            view.reset();
            decided.reset();
            break;
        default:
            if (const auto* f = r.offer.face()) {
                const bool old = n(3) == 0;
                const auto pick = r.offer.press(f->painted - (old ? 1 : 0), "home", By::Touch);
                CHECK(bool(pick) == !old);
                if (pick) { ++picked; CHECK(pick->choice == decided->choice); decided.reset(); }
            }
        }
        const bool should = view && decided && view->of == decided->of && r.now < decided->until && view->options.size() == decided->options.size();
        CHECK(r.there() == should);
        shown += should;
    }
    CHECK(shown > 10000 && picked > 1000);
    std::printf("PASS 300000 things in any order: %zu times a face, %zu picks, never one without its own decision\n", shown, picked);
}

int main() {
    either_first();
    only_the_same();
    changes();
    gone();
    any();
}
