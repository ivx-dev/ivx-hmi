// EXP-T15: "Choice selected via voice, touch or rotary": "Same semantic choiceId; one action admission".
// EXP-T16: "Expired/foreign-profile card selected": "Rejected; zero service execution".
// On the experience layer alone: no screen, no dial and no voice is behind the three ways here.
#include "Choices.h"

#include <cstdio>
#include <cstdlib>
#include <random>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::experience;

struct Rig {
    uint64_t now = 1000;
    struct Run { std::string owner, choice, option; By by; };
    std::vector<Run> ran;  // what a service was told to do
    std::function<void()> meanwhile;
    Choices choices{7, [this] { return now; }, [this](const Choice& c, const Pick& p) {
        ran.push_back({c.owner, c.id, p.option, p.by});
        if (meanwhile) meanwhile();
    }};
    Rig() { choices.profile("ada"); }
    static Choice where(const std::string& id = "where-1") { return {id, "navigation", 7, "ada", 31000, {"home", "work", "lake"}}; }
    Admission pick(By by, const std::string& option, const std::string& id = "where-1") { return choices.choose({id, option, 7, by}); }
};

static void one() {  // EXP-T15
    for (const By first : {By::Voice, By::Touch, By::Dial}) {
        Rig r;
        CHECK(r.choices.offer(Rig::where()).admitted && r.choices.marked() == "home");
        if (first == By::Dial) {
            r.choices.mark(1);
            r.choices.mark(1);
            r.choices.mark(1);  // the end: it stays
            const auto a = r.choices.press();
            CHECK(a.admitted && a.choice == "where-1" && a.option == "lake");
        } else {
            const auto a = r.pick(first, "lake");
            CHECK(a.admitted && a.choice == "where-1" && a.option == "lake");
        }
        CHECK(r.ran.size() == 1 && r.ran[0].choice == "where-1" && r.ran[0].option == "lake" && r.ran[0].by == first && r.ran[0].owner == "navigation");
        // The others come a moment later, with the same option or another one.
        CHECK(!r.pick(By::Voice, "lake").admitted && !r.pick(By::Touch, "home").admitted && !r.choices.press().admitted);
        CHECK(!r.choices.offer(Rig::where()).admitted);  // nor is it offered a second time
        CHECK(r.ran.size() == 1);
    }
    // The second pick comes while its owner is still being told the first.
    Rig r;
    CHECK(r.choices.offer(Rig::where()).admitted);
    r.meanwhile = [&] { if (r.ran.size() < 5) CHECK(!r.pick(By::Touch, "work").admitted); };
    CHECK(r.pick(By::Voice, "work").admitted && r.ran.size() == 1);
    std::puts("PASS EXP-T15 one choice, by voice, touch or the dial: the same id, and one admission");
}

static void not_any_more() {  // EXP-T16
    Rig r;
    CHECK(r.choices.offer(Rig::where()).admitted);
    r.now = 31000;
    CHECK(r.pick(By::Touch, "home").reason == "expired" && r.ran.empty() && !r.choices.open());
    CHECK(!r.choices.offer(Rig::where("where-2")).admitted);
    Rig dial;
    CHECK(dial.choices.offer(Rig::where()).admitted);
    dial.now = 31000;
    CHECK(!dial.choices.press().admitted && dial.ran.empty());
    // Another person is in the car: it is gone, for them, and for the first one when they come back.
    Rig p;
    CHECK(p.choices.offer(Rig::where()).admitted);
    p.choices.profile("ben");
    CHECK(!p.choices.open() && !p.pick(By::Voice, "home").admitted && !p.choices.press().admitted);
    CHECK(p.choices.offer(Rig::where("where-3")).reason == "another person's");
    p.choices.profile("ada");
    CHECK(!p.pick(By::Touch, "home").admitted && p.ran.empty());
    auto anybody = Rig::where("where-4");
    anybody.profile.clear();
    CHECK(p.choices.offer(anybody).admitted);
    p.choices.profile("ben");
    CHECK(p.pick(By::Touch, "home", "where-4").admitted && p.ran.size() == 1);
    // One of another session, another choice, an option it has not, an owner that is away.
    Rig s;
    auto old = Rig::where();
    old.epoch = 6;
    CHECK(!s.choices.offer(old).admitted && s.choices.offer(Rig::where()).admitted);
    CHECK(!s.choices.choose({"where-1", "home", 6, By::Touch}).admitted && !s.pick(By::Touch, "home", "where-0").admitted && !s.pick(By::Voice, "moon").admitted);
    s.choices.withdraw("phone");
    CHECK(s.choices.open().has_value());
    s.choices.withdraw("navigation");
    CHECK(!s.pick(By::Touch, "home").admitted && s.ran.empty());
    std::puts("PASS EXP-T16 expired, another person's, another session's, withdrawn: refused, and no service is told anything");
}

static void offered() {
    Rig r;
    CHECK(r.choices.offer(Rig::where()).admitted);
    auto call = Rig::where("who-1");
    call.owner = "phone";
    CHECK(r.choices.offer(call).reason == "another choice is open" && r.choices.open()->id == "where-1");
    CHECK(r.choices.offer(Rig::where("where-2")).admitted && r.choices.open()->id == "where-2");
    CHECK(!r.pick(By::Touch, "home").admitted && r.ran.empty());  // a finger on the one before
    r.now = 31000;
    call.until = 40000;
    CHECK(r.choices.offer(call).admitted);
    for (const std::vector<std::string>& options : {std::vector<std::string>{}, {"a", "a"}, {"a", ""}}) {
        auto odd = Rig::where("odd");
        odd.until = 40000;
        odd.options = options;
        CHECK(!r.choices.offer(odd).admitted);
    }
    std::puts("PASS one is open: its owner's newer one takes its place, another owner's does not");
}

static void any() {  // any order of anything: no choice is carried out twice, none after its time, none for another person
    std::mt19937 random(15);
    const auto n = [&](int below) { return int(random() % unsigned(below)); };
    Rig r;
    std::vector<Choice> made;
    std::string who = "ada";
    size_t chosen = 0;
    for (int i = 0; i < 200000; ++i) {
        const auto open = r.choices.open();
        const auto before = r.ran.size();
        const bool may = open && r.now < open->until && (open->profile.empty() || open->profile == who);
        switch (n(8)) {
        case 0: { auto c = Rig::where("c" + std::to_string(i)); c.until = r.now + uint64_t(n(50)); c.owner = n(2) ? "navigation" : "phone"; if (n(3) == 0) c.profile = n(2) ? "" : "ben"; if (r.choices.offer(c).admitted) made.push_back(c); break; }
        case 1: case 2: if (!made.empty()) r.pick(n(2) ? By::Voice : By::Touch, "work", made[made.size() - 1 - size_t(n(int(std::min<size_t>(3, made.size()))))].id); break;
        case 3: r.choices.press(); break;
        case 4: r.choices.mark(n(2) ? 1 : -1); break;
        case 5: if (n(10) == 0) r.choices.profile(who = n(2) ? "ada" : "ben"); break;
        case 6: r.now += uint64_t(n(10)); break;
        default: if (n(10) == 0) r.choices.withdraw(n(2) ? "navigation" : "phone"); else r.choices.tick();
        }
        CHECK(r.ran.size() <= before + 1 && (r.ran.size() == before || (may && r.ran.back().choice == open->id && !r.choices.open())));
        chosen += r.ran.size() - before;
    }
    CHECK(chosen > 1000);
    std::printf("PASS 200000 things in any order: %zu choices, each carried out once, in its time, for its person\n", chosen);
}

int main() {
    one();
    not_any_more();
    offered();
    any();
}
