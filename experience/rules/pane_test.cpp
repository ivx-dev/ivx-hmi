// The left pane's rules alone (ivx-docs HMI 20.11a to 20.11e): every state that three applications can reach, with every request
// in it, held to what is written out once more below, in C++. Nothing here is taken from the rules.
//   pane_test IMAGE WALK
#include "Rules.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

using ivx::experience::Rules;
using Atoms = Rules::Atoms;

static int bad = 0;
static void check(bool ok, const std::string& what) {
    if (!ok && ++bad <= 40) std::fprintf(stderr, "FAIL %s\n", what.c_str());
}
static std::string join(const Atoms& atoms) {
    std::string s;
    for (const auto& a : atoms) s += (s.empty() ? "" : " ") + a;
    return s;
}
static bool begins(const std::string& s, const std::string& with) { return s.rfind(with, 0) == 0; }
static bool has(const Atoms& atoms, const std::string& atom) { return std::count(atoms.begin(), atoms.end(), atom) == 1; }

// An application as its plugin.yaml says it: what its fold button means, when its picture may be shown, its priority.
struct App {
    std::string name, kind, sight, rank;
    int number() const { return rank == "first" ? 1 : rank == "second" ? 2 : 3; }
    std::string says() const { return name + "," + kind + "," + sight + "," + rank; }
    Atoms about() const { return {"kind_is(" + kind + ")", "sight_is(" + sight + ")", "rank_is(" + rank + ")"}; }
};
static const App Film{"film", "stays", "parked_only", "second"}, Nav{"nav", "returns", "anytime", "first"}, Radio{"radio", "stays", "gives_way", "second"}, Plain{"plain", "stays", "anytime", "unranked"},
    Other{"other", "returns", "anytime", "unranked"}, Auto{"auto", "returns", "anytime", "first"};

// THE STATE: of every application where it is and how large the person wants it; and what they made of the one that has the pane.
enum class Is { Idle, Pane, Waits, Away };
enum class Stance { None, Here, PutAway, SetAside };
struct Desk {
    std::map<std::string, std::pair<Is, bool>> of;  // over the middle: true
    Stance stance = Stance::None;
    bool operator==(const Desk& o) const { return of == o.of && stance == o.stance; }
};
static const App* holder(const Desk& d, const std::vector<App>& apps) {
    for (const auto& a : apps) if (d.of.at(a.name).first == Is::Pane) return &a;
    return nullptr;
}
// As the rules have it. `sound`: every application in one place, and nothing twice.
static Desk read(const Atoms& state, const std::vector<App>& apps, bool& sound) {
    Desk d;
    const auto n = [&](const std::string& atom) { return size_t(std::count(state.begin(), state.end(), atom)); };
    size_t panes = 0;
    for (const auto& a : apps) {
        const size_t idle = n("idle(" + a.name + ")"), pane = n("pane(" + a.says() + ")");
        size_t waits[2], away[2];
        for (const int over : {0, 1}) {
            const std::string rest = a.says() + (over ? ",over)" : ",beside)");
            waits[over] = n("waits(" + rest), away[over] = n("away(" + rest);
        }
        sound &= idle + pane + waits[0] + waits[1] + away[0] + away[1] == 1;
        panes += pane;
        d.of[a.name] = {idle ? Is::Idle : pane ? Is::Pane : waits[0] + waits[1] ? Is::Waits : Is::Away, pane ? n("wants(over)") == 1 : waits[1] + away[1] == 1};
    }
    const size_t here = n("stance(here)"), put = n("stance(put_away)"), aside = n("stance(set_aside)");
    sound &= panes + n("pane_none") == 1 && n("wants(over)") + n("wants(beside)") == panes && here + put + aside == panes;
    d.stance = here ? Stance::Here : put ? Stance::PutAway : aside ? Stance::SetAside : Stance::None;
    return d;
}

struct World {
    bool call, parked, turned, room;
};
// WHAT THE PANE SHOWS: the least of what the person wants and what the living causes allow.
struct Shown {
    int size = -1;
    std::string why;
};
static Shown shown(const Desk& d, const App* h, const World& w) {
    if (!h) return {};
    if (h->sight == "parked_only" && !w.parked) return {0, "barred"};
    if (d.stance == Stance::PutAway) return {0, "wanted"};
    if (d.stance == Stance::SetAside) return {0, "not_now"};
    if (h->sight == "gives_way" && w.room) return {0, "room"};
    if (!d.of.at(h->name).second) return {1, "wanted"};
    if (w.call) return {1, "in_call"};
    if (w.turned) return {1, "attention"};
    return {2, "wanted"};
}

// WHAT A REQUEST DOES. `said` is what the rules are to conclude, but for denied and kept.
struct Then {
    Desk desk;
    Atoms said = {};
    bool taken = true, denied = false, kept = false;
};
static void leaves(Desk& d, const App& a, Is to) { d.of[a.name].first = to, d.stance = Stance::None; }
static void sits(Desk& d, const App& a) { d.of[a.name].first = Is::Pane, d.stance = Stance::Here; }
// Whether the pane is free for another: nobody's, put away by the person, or of one whose picture may not be shown now.
static bool vacate(Desk& d, const App* h, const World& w) {
    if (!h) return true;
    const bool put = d.stance == Stance::PutAway, barred = h->sight == "parked_only" && !w.parked;
    if (put || barred) leaves(d, *h, put ? Is::Away : Is::Waits);
    return put || barred;
}
static Then open(Desk d, const App& a, const App* h, const World& w, bool able) {
    if (!able || (a.sight == "parked_only" && !w.parked)) return {d, {}, true, true};
    if (h == &a) {
        if (d.stance == Stance::Here && !(a.sight == "gives_way" && w.room)) return {d, {}, true, false, true};
        d.stance = Stance::Here;
        return {d, {"moved"}};
    }
    auto& [is, over] = d.of[a.name];
    if (is == Is::Waits) return {d, {"in_middle(" + a.name + ")"}};
    if (is == Is::Idle) over = false;
    if (vacate(d, h, w)) return sits(d, a), Then{d};
    if (a.number() < h->number()) return leaves(d, *h, Is::Waits), sits(d, a), Then{d, {"to_middle(" + h->name + ")"}};
    is = Is::Waits;
    return {d, {"in_middle(" + a.name + ")"}};
}
static Then seat(Desk d, const App& a, const App* h, const World& w, bool earlier) {
    if (d.of[a.name].first != Is::Waits) return {d, {}, false, true};
    if (a.sight == "parked_only" && !w.parked) return {d};
    if (vacate(d, h, w)) return sits(d, a), Then{d};
    if (a.number() < h->number() || (a.number() == h->number() && earlier)) leaves(d, *h, Is::Waits), sits(d, a);
    return {d};
}
static Then step(Desk d, const App* h, const World& w, const std::string& way) {
    if (!h) return {d, {}, false, true};
    const auto s = shown(d, h, w);
    auto& over = d.of[h->name].second;
    if (way == "larger" && s.size == 1 && !w.call) return over = true, Then{d, {"moved", "to_pane"}};
    if (way == "smaller" && s.size == 2) return over = false, Then{d, {"moved"}};
    if (way == "smaller" && s.size == 1 && h->rank != "first") return over = false, d.stance = Stance::PutAway, Then{d, {"moved"}};
    if (way == "hide" && s.size > 0) return d.stance = h->kind == "stays" ? Stance::PutAway : Stance::SetAside, Then{d, {"moved"}};
    return {d, {"unmoved"}};
}

static size_t walk(const char* image, const std::vector<App>& apps, std::set<std::string>& fired) {
    Rules rules(image);
    for (const auto& a : apps) rules.arrives(a.name);
    rules.put({"+front(home)", "+pane_none"});
    std::map<std::string, std::string> seen{{join(rules.state()), rules.snapshot()}};
    Atoms todo{seen.begin()->first};
    size_t asked = 0;
    static const char* const Size[] = {"folded", "beside", "over"};
    while (!todo.empty()) {
        const auto at = todo.back();
        todo.pop_back();
        const auto snapshot = seen.at(at);
        rules.restore(snapshot);
        const auto before = rules.state();
        bool sound = true;
        const auto was = read(before, apps, sound);
        const auto* h = holder(was, apps);
        const auto ask = [&](const std::string& request, Atoms readings, const Then* then, const App* about = nullptr, const char* who = nullptr) {
            rules.restore(snapshot);
            const auto a = rules.ask(request, readings);
            const auto now = rules.state();
            const auto say = request + ", " + join(readings) + ", in " + at + " -> " + join(a.fired) + " -> " + join(now) + (a.said.empty() ? "" : ", said " + join(a.said));
            ++asked;
            for (const auto& f : a.fired) fired.insert(f.substr(0, f.find('[')));
            check(a.could <= 1, "more than one rule can fire: " + say);
            // A state of the screen: every application is a card in one place or has the pane, one front, nothing between two rules.
            bool good = true;
            const auto is = read(now, apps, good);
            const auto n = [&](const std::string& atom) { return size_t(std::count(now.begin(), now.end(), atom)); };
            size_t up = 0, front = 0, known = 0;
            for (const auto& atom : now) {
                up += begins(atom, "up("), front += begins(atom, "front(");
                for (const char* name : {"shut(", "docked(", "up(", "by(", "front(", "idle(", "waits(", "away(", "pane(", "pane_none", "wants(", "stance("}) known += begins(atom, name);
            }
            good &= front == 1 && up <= 1 && n("front(card)") == up && known == now.size();
            for (const auto& q : apps) {
                const auto shut = n("shut(" + q.name + ")");
                good &= shut + n("docked(" + q.name + ")") + n("up(" + q.name + ")") + (is.of.at(q.name).first == Is::Pane) == 1 && n("by(" + q.name + ",nina)") + n("by(" + q.name + ",person)") == 1 - shut;
            }
            check(good, "not a state of the screen: " + say);
            if (!good) return;
            if (then) {
                check(is == then->desk, "another state than is written here: " + say);
                check(a.said == then->said && a.taken == then->taken && a.denied == then->denied && a.kept == then->kept, "another answer than " + join(then->said) + ": " + say);
                if (!a.taken || a.denied) check(now == before, "it was refused and something changed: " + say);
                if (about && !a.denied && is.of.at(about->name).first == Is::Pane) check(has(now, "by(" + about->name + "," + who + ")"), "not known whose asking it was: " + say);
            } else {
                check(is == was || (is.of.size() == was.of.size() && h && (request == "close(" + h->name + ")" || request == "gone(" + h->name + ")")), "a card's request changed the pane: " + say);
            }
            if (seen.emplace(join(now), rules.snapshot()).second) todo.push_back(join(now));
        };
        for (const bool call : {false, true}) {
            const std::string calls = call ? "call" : "no_call";
            for (const char* r : {"home_asked", "dock_asked"}) ask(r, {calls}, nullptr);
            Then quiet{was};
            if (was.stance == Stance::SetAside) quiet.desk.stance = Stance::Here;
            ask("quiet", {calls}, &quiet);
            for (const auto& a : apps) {
                ask("ask(" + a.name + ")", {calls, "able(" + a.name + ")"}, nullptr);
                for (const char* r : {"close", "gone"}) {
                    Then then{was};
                    if (h == &a) leaves(then.desk, a, Is::Idle), then.desk.of[a.name].second = false;
                    ask(std::string(r) + "(" + a.name + ")", {calls}, h == &a ? &then : nullptr);
                }
                const auto place = was.of.at(a.name).first;
                Then up{was};
                if (place == Is::Waits || place == Is::Away) up.desk.of[a.name] = {Is::Idle, false};
                else up.taken = false, up.denied = true;
                ask("given_up(" + a.name + ")", {calls}, &up);
            }
            for (const std::string car : {"parked", "ready", "driving", "not_known"}) {
                const bool few = car == "ready" || car == "not_known";  // as driving: only what is shown is asked with all four
                for (const auto& a : apps) for (const bool earlier : {false, true}) {
                    if (few) continue;
                    const auto then = seat(was, a, h, {call, car == "parked", false, false}, earlier);
                    ask("seat_asked(" + a.name + ")", {calls, "car_is(" + car + ")", earlier ? "earlier" : "later"}, &then);
                }
                for (const bool room : {false, true}) for (const bool turned : {false, true}) {
                    const World w{call, car == "parked", turned, room};
                    const Atoms with{calls, "car_is(" + car + ")", turned ? "middle_turned" : "middle_quiet", room ? "room_asked" : "no_room_asked"};
                    const auto s = shown(was, h, w);
                    const Then look{was, h ? Atoms{"shows(" + h->name + "," + Size[s.size] + ")", "why(" + s.why + ")"} : Atoms{"shows_none"}};
                    ask("pane_asked", with, &look);
                    if (few) continue;
                    for (const char* way : {"larger", "smaller", "hide"}) {
                        const auto then = step(was, h, w, way);
                        ask(std::string("step(") + way + ")", with, &then);
                    }
                    if (turned) continue;
                    for (const auto& a : apps) for (const bool able : {true, false}) for (const auto& [request, who] : {std::pair("ask_pane(", "person"), std::pair("claim_pane(", "nina")}) {
                        auto readings = with;
                        for (const auto& r : a.about()) readings.push_back(r);
                        readings.push_back((able ? "able(" : "unable(") + a.name + ")");
                        const auto then = open(was, a, h, w, able);
                        ask(request + a.name + ")", readings, &then, &a, who);
                    }
                }
            }
        }
        // Each that waits is asked for, as the host does after a change: in whatever order, the same one has the pane, and none of
        // a higher priority waits for it. (Who is named first here was opened first.)
        Desk ends[2];
        for (const bool back : {false, true}) {
            rules.restore(snapshot);
            for (size_t i = 0; i < apps.size(); ++i) {
                const auto& a = apps[back ? apps.size() - 1 - i : i];
                const auto* now = holder(read(rules.state(), apps, sound), apps);
                rules.ask("seat_asked(" + a.name + ")", {"no_call", "car_is(parked)", !now || &a < now ? "earlier" : "later"});
            }
            ends[back] = read(rules.state(), apps, sound);
            const auto* has_it = holder(ends[back], apps);
            for (const auto& a : apps)
                check(ends[back].of.at(a.name).first != Is::Waits || (has_it && has_it->number() <= a.number()), "a higher priority waits for a lower one, or for nobody: " + at);
        }
        check(ends[0] == ends[1], "who has the pane depends on the order of asking: " + at);
    }
    std::printf("%zu states, %zu requests\n", seen.size(), asked);
    return seen.size();
}

int main(int argc, char** argv) try {
    if (argc < 3) return 2;
    std::set<std::string> fired;
    // How many states each reaches. Another number: look what changed, then write it here.
    const std::vector<std::pair<std::vector<App>, size_t>> walks{
        {{Film, Nav, Radio}, 2740},
        {{Nav, Auto, Radio}, 2740},    // two that return and are first: Android Auto beside navigation
        {{Film, Plain, Radio}, 6020},  // one that has no priority, and does not give way
        {{Nav, Plain, Other}, 2336},   // two without a priority, one of which returns: that alone displaces nobody
    };
    const auto& [apps, states] = walks.at(size_t(std::stoi(argv[2])));
    const auto n = walk(argv[1], apps, fired);
    check(n == states, "it was " + std::to_string(states) + " states");
    std::printf("%zu rules fired\n", fired.size());
    if (argc > 3) for (const auto& f : fired) std::puts(f.c_str());
    if (!bad) std::puts("PASS the pane: in every state one rule at most, a sound screen, and each request does what is written here");
    return bad != 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "FAIL %s\n", e.what());
    return 1;
}
