// EXP-T10: "Explicit user locks right dial to media": "Background Nina offer cannot seize it".
// EXP-T12: "Nina crashes during temporary binding": "Revoke offer; native fallback, no reused epoch".
// EXP-T13: "User cancels temporary activity": "Stale card/binding removed; restore current eligible activity". The binding.
// The policy alone: no dial, no face of one and no Nina is behind it.
#include "Lease.h"

#include <cstdio>
#include <cstdlib>
#include <random>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::experience;

const Bound Media{"media", "browse", "albums"}, Radio{"radio", "tune", "fm"}, Hers{"find-a-place", "choose", "places"};

struct Rig {
    uint64_t now = 1000;
    Lease lease;
    explicit Rig(uint64_t longest = 60000) : lease(7, [this] { return now; }, longest) {
        lease.profile("ada");
        lease.session("s1");
        for (const char* one : {"browse", "tune", "choose"}) lease.available(one, true);
        lease.foreground(Media);
        CHECK(native(Media));
    }
    DialOffer of(const std::string& id, bool asked = true) const { return {id, "s1", 7, "ada", Hers, asked, now + 5000}; }
    Lent ask(const DialOffer& o) { return lease.offer(o).lent; }
    bool native(const Bound& b) { const auto n = lease.now(); return n.bound == b && !n.nina; }
    bool hers() { const auto n = lease.now(); return n.bound == Hers && n.nina; }
};

static void locked() {
    Rig r;
    r.lease.lock(true);
    const auto at = r.lease.now().revision;
    CHECK(r.ask(r.of("a", false)) == Lent::Denied && r.ask(r.of("b")) == Lent::Denied);
    CHECK(r.native(Media) && r.lease.now().revision == at);  // a turn in the hand is still for media
    r.lease.lock(false);
    CHECK(r.ask(r.of("c", false)) == Lent::Denied && r.native(Media));  // of the background: not without a lock either
    CHECK(r.ask(r.of("d")) == Lent::Granted && r.hers() && r.lease.now().revision == at + 1);
    r.lease.lock(true);  // while she has it
    CHECK(r.native(Media) && r.ask(r.of("d")) == Lent::Denied);
    std::puts("PASS EXP-T10 the person keeps the dial: no offer of hers takes it, and one she had goes");
}

static void crashed() {
    Rig r;
    CHECK(r.ask(r.of("a")) == Lent::Granted && r.hers());
    const auto at = r.lease.now().revision;
    r.lease.session("");
    CHECK(r.native(Media) && r.lease.now().revision > at);
    CHECK(r.ask(r.of("b")) == Lent::Denied);  // a late word of the dead one
    r.lease.session("s2");
    CHECK(r.native(Media) && r.ask(r.of("c")) == Lent::Denied);
    auto again = r.of("a");
    again.session = "s2";
    CHECK(r.ask(again) == Lent::Denied && r.native(Media));  // what she had is not taken up
    auto fresh = r.of("d");
    fresh.session = "s2";
    auto old = fresh;
    old.epoch = 6;
    CHECK(r.ask(old) == Lent::Denied && r.ask(fresh) == Lent::Granted && r.hers());
    std::puts("PASS EXP-T12 she dies with the dial lent to her: it is the native one's at once, and nothing of the dead session counts");
}

static void cancelled() {
    Rig r;
    CHECK(r.ask(r.of("a")) == Lent::Granted);
    r.lease.foreground(Radio);  // meanwhile the person went to the radio
    CHECK(r.hers());
    r.lease.over("a");
    CHECK(r.native(Radio) && r.ask(r.of("a")) == Lent::Denied);  // what is in front now, not what was
    CHECK(r.ask(r.of("b")) == Lent::Granted);
    r.lease.available("tune", false);
    r.lease.over("b");
    CHECK(!r.lease.now().bound);  // what is in front cannot be turned: nothing
    r.lease.over("early");
    CHECK(r.ask(r.of("early")) == Lent::Denied);  // cancelled before it came
    std::puts("PASS EXP-T13 the person cancels: the dial is for what is in front now, and the cancelled one does not come back");
}

static void ends() {
    for (int what = 0; what < 5; ++what) {
        Rig r;
        CHECK(r.ask(r.of("a")) == Lent::Granted && r.hers());
        if (what == 0) r.now += 5000;
        if (what == 1) r.lease.call(true);
        if (what == 2) r.lease.profile("ben");
        if (what == 3) r.lease.available("choose", false);
        if (what == 4) { auto o = r.of("b"); o.bound.target = "streets"; CHECK(r.ask(o) == Lent::Granted && r.lease.now().bound->target == "streets"); r.lease.over("a"); CHECK(r.lease.now().nina); r.lease.over("b"); }
        CHECK(r.native(Media));
        r.lease.call(false);
        r.lease.profile("ada");
        r.lease.available("choose", true);
        CHECK(r.ask(r.of("a")) == Lent::Denied && r.native(Media));
    }
    Rig r;
    r.lease.turning(true);
    CHECK(r.ask(r.of("a")) == Lent::Deferred && r.native(Media));
    r.lease.turning(false);
    r.lease.call(true);
    CHECK(r.ask(r.of("a")) == Lent::Deferred);
    r.lease.call(false);
    auto longer = r.of("a");
    longer.until = r.now + 600000;
    CHECK(r.lease.offer(longer).until == r.now + 60000);
    r.now += 60000 - 1;
    CHECK(r.ask(longer) == Lent::Granted && r.hers());
    ++r.now;
    CHECK(r.native(Media));  // offered again and again it is not hers for ever
    // The answer says so, and not only what follows from it.
    auto late = r.of("late");
    late.until = r.now;
    CHECK(r.ask(late) == Lent::Denied);
    r.lease.available("choose", false);
    CHECK(r.ask(r.of("none")) == Lent::Denied);
    r.lease.available("choose", true);
    CHECK(r.ask(r.of("older")) == Lent::Granted && r.ask(r.of("newer")) == Lent::Granted && r.ask(r.of("older")) == Lent::Denied && r.hers());
    // The next person has not kept the dial for anything.
    r.lease.lock(true);
    r.lease.profile("ben");
    auto bens = r.of("bens");
    bens.profile = "ben";
    CHECK(r.ask(bens) == Lent::Granted);
    r.lease.profile("ada");
    Rig brief(2000);  // as the configuration says
    CHECK(brief.lease.offer(brief.of("a")).until == brief.now + 2000);
    auto ben = r.of("x");
    ben.profile = "ben";
    CHECK(r.ask(ben) == Lent::Denied);
    std::puts("PASS a lease ends with its time, a call, another person, its capability and her next task; a hand that turns is waited for");
}

static void any() {
    std::mt19937 random(10);
    const auto n = [&](int below) { return int(random() % unsigned(below)); };
    Rig r;
    std::string who = "ada", nina = "s1";
    bool locked = false, call = false, turning = false;
    uint64_t revision = r.lease.now().revision, lent = 0;
    for (int i = 0; i < 300000; ++i) {
        const auto was = r.lease.now();
        bool offered = false;
        switch (n(9)) {
        case 0: case 1: case 2: {
            auto o = r.of("i" + std::to_string(i - n(4)), n(4));
            o.session = n(8) ? nina : "s0";
            o.profile = n(8) ? who : "eve";
            const auto lentNow = r.ask(o);
            offered = lentNow == Lent::Granted;
            CHECK(!offered || (o.asked && !locked && !call && !turning && o.session == nina && !nina.empty() && o.profile == who));
            lent += offered;
            break;
        }
        case 3: r.lease.lock(locked = n(3) == 0); break;
        case 4: r.lease.call(call = n(4) == 0); break;
        case 5: r.lease.turning(turning = n(3) == 0); break;
        case 6: r.now += uint64_t(n(3000)); break;
        case 7: if (n(4) == 0) r.lease.session(nina = n(2) ? "" : "s" + std::to_string(1 + n(3))); else if (n(4) == 0) { r.lease.profile(who = n(2) ? "ada" : "ben"); locked = locked && false; r.lease.lock(false); } break;
        default: r.lease.foreground(n(2) ? Media : Radio);
        }
        const auto now = r.lease.now();
        CHECK(!now.nina || (!locked && !call && !nina.empty()));
        CHECK(now.nina <= (was.nina || offered));                               // it becomes hers by a grant alone
        CHECK((now.revision > revision) == !(now.bound == was.bound && now.nina == was.nina) || offered);
        revision = now.revision;
    }
    CHECK(lent > 5000);
    std::printf("PASS 300000 things in any order: lent %llu times, never while locked, in a call or without her\n", (unsigned long long)lent);
}

int main() {
    locked();
    crashed();
    cancelled();
    ends();
    any();
}
