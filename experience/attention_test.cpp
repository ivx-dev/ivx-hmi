// IVX-EXP 5.1, the reducer. "For identical input cuts and initial state, permutations preserving source causality must select
// the same winner"; "Replay the recorded cuts exactly".
// EXP-T14: "Previous activity terminated while modal active": "Safe native fallback, not invalid return target".
// EXP-T34: "Background notice flood": "Bounded, coalesced or expired queue; cancellation/call path responsive".
// EXP-T35: "Policy with unknown priority/class": "Config rejected; reviewed fallback remains".
// VAL-IT27 (ivx-docs IVX-VAL v0.2): "Equal-rank sources with different local counters, duplicates and session resets.
// Permute within a cut and across cuts": seeded() below; flood() and sources() are its hand-written halves.
// The policy alone: no plugin, no screen and no call is behind it.
#include "Attention.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::experience;
using Took = Attention::Took;

static AttentionPolicy reviewed() {
    return {{{"ringing", "call"}, {"opened", "explicit"}, {"asked", "voice"}, {"playing", "foreground"}, {"notice", "notice"}},
            {{"nina", {"asked"}}, {"notices", {"notice"}}, {"phone", {"ringing"}}, {"shell", {"opened", "playing"}}}};
}

struct Rig {
    uint64_t now = 1000;
    Attention a{[this] { return now; }};
    std::map<std::string, uint64_t> session, sequence;
    Rig() {
        CHECK(a.policy(reviewed()).empty());
        for (const char* one : {"nina", "notices", "phone", "shell"}) begin(one);
        for (const char* one : {"radio", "map", "call", "places", "mail"}) a.activity(one, true);
        a.profile("ada");
    }
    void begin(const std::string& source) {
        session[source] = *a.begin(source);
        sequence[source] = 0;
    }
    Took put(const std::string& source, const std::string& id, const std::string& activity, const std::string& kind, uint64_t lasts = 100000,
             const std::string& profile = "") {
        return a.event({source, session[source], ++sequence[source], false, {id, activity, kind, profile, now + lasts}});
    }
    Took end(const std::string& source, const std::string& id) { return a.event({source, session[source], ++sequence[source], true, {id, "", "", "", 0}}); }
    std::string front() { return a.tick().activity; }
};

static void interrupted() {
    Rig r;
    CHECK(r.front().empty() && r.a.holds());
    CHECK(r.put("shell", "1", "radio", "playing") == Took::Taken);
    CHECK(r.a.front().activity.empty());  // later arrivals join the next tick
    CHECK(r.front() == "radio");
    const auto at = r.a.front().revision;
    CHECK(r.front() == "radio" && r.a.front().revision == at);
    r.put("nina", "1", "places", "asked");
    CHECK(r.front() == "places" && r.a.front().revision == at + 1);
    r.put("phone", "1", "call", "ringing");
    CHECK(r.front() == "call" && r.a.holds());
    r.end("phone", "1");
    CHECK(!r.a.holds());  // revocation fences at once, before the next tick
    CHECK(r.front() == "places");
    r.now += 100000;  // hers and the radio's have run out; the radio is still there
    CHECK(!r.a.holds() && r.front() == "radio" && r.a.front().claim.empty() && r.a.holds());
    // A rank that a source gives itself is none.
    CHECK(r.put("nina", "2", "places", "ringing") == Took::Refused && r.put("notices", "1", "mail", "opened") == Took::Refused);
    CHECK(r.front() == "radio");
    // Its other word for a claim is the claim now, also when it is one that it may not say.
    r.put("nina", "2", "places", "asked");
    CHECK(r.front() == "places" && r.put("nina", "2", "mail", "asked") == Took::Taken && !r.a.holds() && r.front() == "mail");
    CHECK(r.put("nina", "2", "mail", "ringing") == Took::Refused && r.front() == "radio");
    CHECK(r.put("nina", "2", "nowhere", "asked") == Took::Taken && r.front() == "radio");  // nobody said that it is there
    r.end("nina", "2");
    // Another person's.
    r.put("nina", "3", "places", "asked", 5000, "bob");
    CHECK(r.front() == "radio");
    r.a.profile("bob");
    CHECK(r.front() == "places");
    r.a.profile("ada");
    CHECK(!r.a.holds() && r.front().empty());  // and where the one before was is not where this one was
    std::puts("PASS 5.1 a call comes before her card, that before the radio; what ends is fenced at once");
}

static void back() {
    {
        Rig r;
        r.put("shell", "1", "map", "opened", 10);
        CHECK(r.front() == "map");
        r.put("shell", "1", "radio", "opened", 10);
        CHECK(r.front() == "radio");
        r.now += 10;
        CHECK(r.front() == "radio");  // the latest, of two that are there
        r.a.activity("radio", false);
        CHECK(r.front() == "map");
    }
    Rig r;
    r.put("shell", "1", "map", "playing", 10);
    CHECK(r.front() == "map");
    r.put("shell", "2", "radio", "opened", 10);
    CHECK(r.front() == "radio");
    r.put("nina", "1", "places", "asked");
    r.now += 10;
    CHECK(r.front() == "places");
    r.a.activity("radio", false);  // it dies under her card
    r.end("nina", "1");
    CHECK(r.front() == "map" && r.a.front().claim.empty());
    r.a.activity("radio", true);  // and is there again: nobody was in the new one
    CHECK(r.front() == "map");
    r.a.activity("map", false);
    CHECK(!r.a.holds() && r.front().empty() && r.a.holds());
    // What the person closed is not come back to.
    r.put("shell", "3", "radio", "opened");
    CHECK(r.front() == "radio");
    r.end("shell", "3");
    CHECK(r.front().empty());
    // Nor a call, a notice or a card of hers.
    r.put("phone", "1", "call", "ringing", 10);
    CHECK(r.front() == "call");
    r.now += 10;
    CHECK(r.front().empty());
    std::puts("PASS EXP-T14 what was before is gone: the next that is there, else Home");
}

static void flood() {
    Rig r;
    r.put("shell", "1", "radio", "playing");
    // The same notice said over and over is one.
    for (int i = 0; i < 10000; ++i) CHECK(r.put("notices", "same", "mail", "notice") == Took::Taken);
    r.front();
    CHECK(r.a.cut().claims.size() == 2 && r.a.front().activity == "radio");
    CHECK(r.end("notices", "same") == Took::Taken);
    // Each another: bounded, and then the source counts for nothing until it has said what holds.
    int full = 0;
    for (int i = 0; i < 10000; ++i) {
        const auto took = r.put("notices", std::to_string(i), "mail", "notice");
        full += took == Took::Full;
        CHECK(took == (i < int(Attention::Each) ? Took::Taken : i == int(Attention::Each) ? Took::Full : Took::Gap));
    }
    CHECK(full == 1 && r.a.wants() == std::vector<std::string>{"notices"});
    CHECK(r.put("phone", "1", "call", "ringing") == Took::Taken && r.front() == "call" && r.a.cut().claims.size() == 2);
    CHECK(r.end("phone", "1") == Took::Taken && r.front() == "radio");
    CHECK(r.a.snapshot("notices", r.session["notices"], r.sequence["notices"], {{"z", "mail", "notice", "", r.now + 10}}));
    CHECK(r.a.wants().empty());
    r.front();
    CHECK(r.a.cut().claims.size() == 2);
    // Expired ones make room; when all is full an end is taken, and a new word for one of them.
    for (size_t i = 1; i < Attention::Each; ++i) CHECK(r.put("notices", "y" + std::to_string(i), "mail", "notice", 10) == Took::Taken);
    CHECK(r.put("notices", "z", "mail", "notice", 10) == Took::Taken && r.end("notices", "z") == Took::Taken && r.put("notices", "x", "mail", "notice", 10) == Took::Taken);
    r.now += 10;
    CHECK(r.put("notices", "w", "mail", "notice") == Took::Taken);
    std::puts("PASS EXP-T34 a flood of notices is bounded, one for each, and holds up neither a call nor its end");
}

static void policy() {
    Rig r;
    r.put("shell", "1", "radio", "playing");
    r.put("phone", "1", "call", "ringing");
    CHECK(r.front() == "call");
    auto bad = reviewed();
    bad.kinds["notice"] = "urgent";
    CHECK(r.a.policy(bad).find("urgent") != std::string::npos);
    bad = reviewed();
    bad.sources["nina"].insert("takes-it-all");
    CHECK(r.a.policy(bad).find("takes-it-all") != std::string::npos);
    bad = reviewed();
    for (int i = 0; i < 5; ++i) bad.sources["s" + std::to_string(i)] = {"notice"};
    CHECK(!r.a.policy(bad).empty());
    bad = reviewed();
    bad.sources[""] = {"notice"};
    CHECK(!r.a.policy(bad).empty());
    CHECK(r.front() == "call" && r.a.cut().policy == 1 && r.put("notices", "1", "mail", "notice") == Took::Taken);
    // One that is taken counts at once: the phone is none of its sources.
    auto other = reviewed();
    other.sources.erase("phone");
    CHECK(r.a.policy(other).empty() && !r.a.holds() && r.front() == "radio" && r.a.cut().policy == 2);
    CHECK(!r.a.begin("phone") && r.put("phone", "2", "call", "ringing") == Took::Old);
    std::puts("PASS EXP-T35 a policy with an unknown rank or kind is refused whole, and the one before stays");
}

static void sources() {
    Rig r;
    r.put("shell", "1", "radio", "opened");
    r.put("phone", "1", "call", "ringing");
    CHECK(r.a.event({"phone", r.session["phone"], 1, true, {"1", "", "", "", 0}}) == Took::Repeated && r.front() == "call");
    ++r.sequence["phone"];  // one is lost
    CHECK(r.put("phone", "2", "call", "ringing") == Took::Gap && !r.a.holds() && r.front() == "radio");
    CHECK(r.put("phone", "3", "call", "ringing") == Took::Gap && r.a.wants() == std::vector<std::string>{"phone"});
    const auto session = r.session["phone"];
    const AttentionClaim ring{"1", "call", "ringing", "", r.now + 1000};
    std::vector<AttentionClaim> many(Attention::Each + 1, ring);
    for (size_t i = 0; i < many.size(); ++i) many[i].id = std::to_string(i);
    CHECK(!r.a.snapshot("phone", session, 0, {ring}));               // older than what was read
    CHECK(!r.a.snapshot("phone", session, 9, {ring, ring}));         // one id twice
    CHECK(!r.a.snapshot("phone", session, 9, {{"1", "call", "opened", "", r.now + 1000}}));
    CHECK(!r.a.snapshot("phone", session, 9, many));
    CHECK(r.front() == "radio" && r.a.snapshot("phone", session, 9, {ring}) && r.front() == "call");
    CHECK(r.a.event({"phone", session, 9, true, {"1", "", "", "", 0}}) == Took::Repeated);
    // It starts anew: nothing of before counts, and what comes late from before is not read.
    r.begin("phone");
    CHECK(!r.a.holds() && r.a.event({"phone", session, 10, false, ring}) == Took::Old && !r.a.snapshot("phone", session, 11, {ring}));
    CHECK(r.front() == "radio");
    CHECK(r.put("phone", "1", "call", "ringing") == Took::Taken && r.front() == "call");
    r.a.gone("phone");
    CHECK(!r.a.holds() && r.front() == "radio");
    // Equal rank: who is in front stays; with nobody in front, the lower name of the source, whatever its counter says.
    auto even = reviewed();
    even.sources["a"] = even.sources["b"] = {"playing"};
    Rig e;
    CHECK(e.a.policy(even).empty());
    e.begin("a");
    e.begin("b");
    for (int i = 0; i < 88; ++i) e.end("a", "none");
    e.put("b", "1", "map", "playing");
    e.put("a", "1", "radio", "playing");
    CHECK(e.front() == "radio");
    e.end("a", "1");
    CHECK(e.front() == "map");
    e.put("a", "2", "radio", "playing");
    CHECK(e.front() == "map");
    std::puts("PASS 5.1 a source is read in its order; with a hole or anew, nothing of it counts until it is whole");
}

// The same events in any order that keeps each source's own: the same in front, and the recorded cut gives it again.
static void orders() {
    std::mt19937 any(17);
    const char* names[] = {"nina", "notices", "phone", "shell"};
    const char* kinds[] = {"asked", "notice", "ringing", "playing"};
    const char* activities[] = {"radio", "map", "call", "places", "mail"};
    int calls = 0, homes = 0;
    for (int round = 0; round < 3000; ++round) {
        std::vector<std::vector<Attention::Event>> said(4);
        for (int s = 0; s < 4; ++s)
            for (uint64_t n = 1, all = any() % 5; n <= all; ++n)
                said[size_t(s)].push_back({names[s], uint64_t(s + 1), n, any() % 3 == 0,
                                           {std::to_string(any() % 3), activities[any() % 5], kinds[s], any() % 4 ? "" : "bob", 1000 + any() % 3}});
        std::string first;
        for (int order = 0; order < 4; ++order) {
            Rig r;
            std::vector<size_t> next(4), turns;
            for (size_t s = 0; s < 4; ++s) turns.insert(turns.end(), said[s].size(), s);
            std::shuffle(turns.begin(), turns.end(), any);
            for (const auto s : turns) CHECK(r.a.event(said[s][next[s]++]) == Took::Taken);
            const auto front = r.a.tick();
            const auto told = front.activity + '|' + front.source + '|' + front.claim;
            const auto again = Attention::choose(r.a.cut());
            CHECK(again.activity + '|' + again.source + '|' + again.claim == told && r.a.holds());
            if (order) CHECK(told == first);
            else first = told;
            bool ringing = false;
            for (const auto& one : r.a.cut().claims) ringing |= one.source == "phone";
            CHECK(ringing == (front.source == "phone"));  // nothing comes before a call
            calls += ringing;
            homes += front.activity.empty();
        }
    }
    CHECK(calls > 500 && homes > 100);
    std::puts("PASS 5.1 the order in which sources are heard does not matter, and a recorded cut chooses the same");
}

// Three sources of one rank, each with its own counter, say, repeat, end and start anew in an order that a seed gives.
// What is in front at each tick is what 5.1 says of the model of what they hold: the incumbent's activity, else the lowest
// source, then the lowest claim. `turns` shuffles only whose turn it is between two ticks: the cuts are the same.
static std::string run(unsigned seed, unsigned turns, int& overflows, int& ties) {
    std::mt19937 any(seed), turn(turns);
    const std::vector<std::string> names{"a", "b", "c"}, activities{"radio", "map", "places"};
    auto even = reviewed();
    for (const auto& name : names) even.sources[name] = {"playing"};
    Rig r;
    CHECK(r.a.policy(even).empty());
    struct Model {
        std::map<std::string, std::string> claims;  // id -> activity
        bool whole = true;
        uint64_t read = 0;                     // the last sequence that was taken up
        std::vector<Attention::Event> said;        // in this session
    };
    std::map<std::string, Model> model;
    for (const auto& name : names) r.begin(name);
    std::string incumbent, trace;
    for (int cut = 0; cut < 200; ++cut) {
        // What each does until the next tick: decided first, so that the order between them is free.
        std::vector<std::vector<unsigned>> does(names.size());
        for (auto& one : does)
            for (unsigned n = any() % 6; n; --n) one.push_back(unsigned(any()));
        std::vector<size_t> order;
        for (size_t s = 0; s < names.size(); ++s) order.insert(order.end(), does[s].size(), s);
        std::shuffle(order.begin(), order.end(), turn);
        std::vector<size_t> next(names.size());
        for (const auto s : order) {
            const auto& name = names[s];
            auto& m = model[name];
            const unsigned what = does[s][next[s]++];
            const auto id = std::to_string((what >> 8) % 11);  // more ids than a source may hold
            const auto activity = activities[(what >> 16) % activities.size()];
            const auto kind = what % 16;
            if (kind == 0) {  // it starts anew; what it said before comes late
                const auto old = m.said;
                const auto session = r.session[name];
                r.begin(name);
                m = {};
                CHECK(r.session[name] > session);
                for (const auto& e : old) CHECK(r.a.event(e) == Took::Old);
                if (!incumbent.empty() && r.a.front().source == name) CHECK(!r.a.holds());  // no stale grant
            } else if (kind == 1 && !m.said.empty()) {  // one of them again
                const auto& e = m.said[(what >> 4) % m.said.size()];
                CHECK(r.a.event(e) == (e.sequence <= m.read ? Took::Repeated : Took::Gap));
            } else if (kind == 2 && !m.whole) {  // it says all it claims anew
                CHECK(r.a.snapshot(name, r.session[name], r.sequence[name], {{id, activity, "playing", "", r.now + 100000}}));
                m.claims = {{id, activity}};
                m.whole = true;
                m.read = r.sequence[name];
            } else {
                const bool ends = kind < 6;
                const Attention::Event e{name, r.session[name], ++r.sequence[name], ends,
                                         {id, ends ? "" : activity, ends ? "" : "playing", "", ends ? 0 : r.now + 100000}};
                const auto took = r.a.event(e);
                m.said.push_back(e);
                if (m.whole) m.read = e.sequence;
                if (!m.whole) CHECK(took == Took::Gap);
                else if (!ends && !m.claims.count(id) && m.claims.size() >= Attention::Each) {
                    CHECK(took == Took::Full);
                    m.claims.clear();
                    m.whole = false;
                    ++overflows;
                } else {
                    CHECK(took == Took::Taken);
                    if (ends) m.claims.erase(id);
                    else m.claims[id] = activity;
                }
            }
        }
        std::string winner, by, claim;
        size_t eligible = 0, sourcesThere = 0;
        for (const auto& [name, m] : model) {
            eligible += m.claims.size();
            sourcesThere += !m.claims.empty();
        }
        for (const bool stays : {true, false}) {
            for (const auto& [name, m] : model)  // both maps are in the order of bytes
                for (const auto& [id, activity] : m.claims)
                    if (winner.empty() && (!stays || activity == incumbent)) winner = activity, by = name, claim = id;
        }
        const auto front = r.a.tick();
        CHECK(r.a.cut().claims.size() == eligible && eligible <= Attention::Sources * Attention::Each);  // bounded
        const auto again = Attention::choose(r.a.cut());  // the recorded cut, replayed
        CHECK(again.activity == front.activity && again.source == front.source && again.claim == front.claim && r.a.holds());
        if (!winner.empty()) CHECK(front.activity == winner && front.source == by && front.claim == claim);
        else CHECK(front.claim.empty());  // nobody claims it: Home, or back
        ties += sourcesThere > 1;
        incumbent = front.activity;
        trace += front.activity + '|' + front.source + '|' + front.claim + ';';
        // What is taken back after the choice is fenced at once.
        if (!front.claim.empty() && any() % 4 == 0) {
            CHECK(r.a.event({by, r.session[by], ++r.sequence[by], true, {claim, "", "", "", 0}}) == Took::Taken);
            model[by].claims.erase(claim);
            model[by].read = r.sequence[by];
            CHECK(!r.a.holds());
        }
    }
    return trace;
}

static void seeded() {
    int overflows = 0, ties = 0;
    for (unsigned seed = 1; seed <= 50; ++seed) {
        const auto first = run(seed, 1, overflows, ties);
        for (unsigned turns = 1; turns <= 4; ++turns) CHECK(run(seed, turns, overflows, ties) == first);  // also the same seed again
    }
    CHECK(overflows > 100 && ties > 1000);
    std::puts("PASS VAL-IT27 equal ranks, interleaved by a seed with repeats and new sessions: the winner of 5.1, the same again, bounded, nothing stale");
}

int main() {
    interrupted();
    back();
    flood();
    policy();
    sources();
    orders();
    seeded();
}
