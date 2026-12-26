// The left pane's rules alone (ivx-docs HMI 20.11a, 20.11c, 20.11d): every state that three applications can reach, with every request
// in it, held to what always holds. Nothing here is taken from the rules: what the pane shows and what a step does are
// written out once more below, in C++, and the rules must say the same.
//   pane_test IMAGE
#include "Rules.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

using ivx::experience::Rules;
using Atoms = Rules::Atoms;

// How many states three applications reach, in each of the four walks. Another number: look what changed, then write it here.
constexpr size_t States = 1944;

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

// An application as its plugin.yaml says it: what a step smaller means, and when its picture may be shown.
struct App {
    std::string name, kind, sight, rank;
};
static const App Film{"film", "stays", "parked_only", "second"}, Nav{"nav", "returns", "anytime", "first"}, Radio{"radio", "stays", "gives_way", "second"}, Plain{"plain", "stays", "anytime", "unranked"},
    Other{"other", "returns", "anytime", "unranked"}, Auto{"auto", "returns", "anytime", "first"};
static std::vector<App> apps;

// The pane as the state has it.
struct Pane {
    std::string of, kind, sight, rank;  // nobody's: of is empty
    int wants = -1;               // 0 folded, 1 beside the middle, 2 over it
    int middle = 0;               // the person's attention there: 0 none, 1 it is there, 2 on a view that they opened for all that is free
};
static const char* const Size[] = {"folded", "beside", "over"};
static Pane pane(const Atoms& state) {
    Pane p;
    for (const auto& a : state) {
        if (begins(a, "pane(")) {
            const auto c1 = a.find(','), c2 = a.find(',', c1 + 1), c3 = a.find(',', c2 + 1);
            p.of = a.substr(5, c1 - 5), p.kind = a.substr(c1 + 1, c2 - c1 - 1), p.sight = a.substr(c2 + 1, c3 - c2 - 1), p.rank = a.substr(c3 + 1, a.size() - c3 - 2);
        }
        for (int s = 0; s < 3; ++s) if (a == std::string("wants(") + Size[s] + ")") p.wants = s;
        p.middle += a == "attending" ? 1 : a == "opened" ? 2 : 0;
    }
    return p;
}

// WHAT THE PANE SHOWS, from 20.11a: the least of what the person wants and what the living causes allow. A picture
// that may not be shown: nothing. A call, or the person's attention in the middle: beside the middle at most. A view that
// they opened there, with the tip `full`: nothing of an occupant that says it gives way (20.11c).
struct Shown {
    int size = -1;
    std::string why;
};
static Shown shown(const Pane& p, bool call, bool parked) {
    if (p.of.empty()) return {};
    if (p.sight == "parked_only" && !parked) return {0, "barred"};
    if (p.wants > 0 && p.middle == 2 && p.sight == "gives_way") return {0, "room"};
    if (p.wants == 2 && call) return {1, "in_call"};
    if (p.wants == 2 && p.middle) return {1, "attention"};
    return {p.wants, "wanted"};
}
// WHAT A STEP DOES: it moves what is seen by one, or it is not taken. Not taken: a picture that may not be shown; over
// the middle while a call has it; past either end; and no swipe takes an application that returns off the screen.
static bool moves(const std::string& way, const Pane& p, bool call, bool parked) {
    const auto s = shown(p, call, parked);
    if (s.why == "barred") return false;
    if (way == "larger") return s.size == 0 || (s.size == 1 && !call);
    if (way == "smaller") return s.size == 2 || (s.size == 1 && p.kind == "stays");
    if (way == "hide") return s.size >= 1;
    return s.size == 0;  // forth
}

// WHERE AN APPLICATION WITH THE TIP `left` OPENS (20.11c, 20.11d): it never takes the pane from one whose priority is the same
// or higher. If another has the pane: whose the pane is then, and whether that
// other one goes on in the middle.
static bool before_(const std::string& a, const std::string& b) {
    const auto number = [](const std::string& rank) { return rank == "first" ? 1 : rank == "second" ? 2 : 3; };
    return number(a) < number(b);
}
struct Seat {
    bool pane = true, before = false;
};
static Seat seat(const App& a, const Pane& p, bool call, bool parked) {
    if (p.of.empty() || shown(p, call, parked).size == 0) return {};                       // free, or nothing is seen of it
    if (before_(a.rank, p.rank)) return {true, true};
    return {false, false};
}

static void walk(const char* image, std::vector<App> of) {
    apps = std::move(of);
    Rules rules(image);
    for (const auto& a : apps) rules.arrives(a.name);
    rules.put({"+front(home)", "+pane_none", "+not_attending"});
    std::map<std::string, std::string> seen{{join(rules.state()), rules.snapshot()}};
    Atoms todo{seen.begin()->first};
    size_t asked = 0, steps = 0, taken_steps = 0, looks = 0, opened = 0;
    std::set<std::string> fired;
    while (!todo.empty()) {
        const auto at = todo.back();
        todo.pop_back();
        rules.restore(seen.at(at));
        const auto before = rules.state();
        const auto was = pane(before);
        for (const std::string call : {"call", "no_call"}) for (const std::string can : {"able", "unable"}) {
            struct Ask {
                std::string name, about;  // the request; the application or the way it is about
                Atoms readings;           // what goes with it, beside the call
            };
            std::vector<Ask> requests;
            for (const auto& a : apps) {
                const auto able = can + "(" + a.name + ")";
                for (const char* r : {"ask", "switch", "close", "rested", "faded", "gone"}) requests.push_back({r, a.name, {able}});
                for (const char* car : {"parked", "driving"}) requests.push_back({"ask_pane", a.name, {able, "kind_is(" + a.kind + ")", "sight_is(" + a.sight + ")", "rank_is(" + a.rank + ")", std::string("car_is(") + car + ")"}});
                for (const char* settings : {"at_settings", "not_at_settings"}) {
                    requests.push_back({"claim", a.name, {able, settings}});
                    requests.push_back({"claim_pane", a.name, {able, settings, "kind_is(" + a.kind + ")", "sight_is(" + a.sight + ")", "rank_is(" + a.rank + ")"}});
                }
            }
            if (can == "able") {  // of what is about no application: once
                for (const char* r : {"home_asked", "settings_asked", "dock_asked", "turned", "turned_back", "view_opened", "view_left"}) requests.push_back({r, "", {}});
                requests.push_back({"close_asked", "", {"was_none"}});
                for (const char* car : {"parked", "ready", "driving", "not_known"}) {
                    requests.push_back({"pane_asked", "", {std::string("car_is(") + car + ")"}});
                    for (const char* way : {"larger", "smaller", "hide", "forth"}) requests.push_back({"step", way, {std::string("car_is(") + car + ")"}});
                }
            }
            for (const auto& [name, about, with] : requests) {
                rules.restore(seen.at(at));
                const auto request = about.empty() ? name : name + "(" + about + ")";
                Atoms readings{call};
                readings.insert(readings.end(), with.begin(), with.end());
                const auto a = rules.ask(request, readings);
                const auto now = rules.state();
                const auto is = pane(now);
                const auto say = request + ", " + join(readings) + ", in " + at + " -> " + join(a.fired) + " -> " + join(now) + (a.said.empty() ? "" : ", said " + join(a.said));
                ++asked;
                for (const auto& f : a.fired) fired.insert(f.substr(0, f.find('[')));
                check(a.could <= 1, "more than one rule can fire: " + say);
                const bool in_call = call == "call", parked = has(readings, "car_is(parked)");

                // A state of the screen: every application in one place, one front, one answer of each pair.
                const auto n = [&](const std::string& atom) { return std::count(now.begin(), now.end(), atom); };
                size_t up = 0, front = 0, panes = 0, wants = 0;
                for (const auto& atom : now) up += begins(atom, "up("), front += begins(atom, "front("), panes += begins(atom, "pane("), wants += begins(atom, "wants(");
                bool sound = front == 1 && up <= 1 && size_t(n("front(card)")) == up && panes + n("pane_none") == 1 && wants == panes && n("attending") + n("opened") + n("not_attending") == 1;
                for (const auto& q : apps) {
                    const auto shut = n("shut(" + q.name + ")"), by = n("by(" + q.name + ",nina)") + n("by(" + q.name + ",person)");
                    sound &= shut + n("docked(" + q.name + ")") + n("up(" + q.name + ")") + (is.of == q.name) == 1 && by == 1 - shut;
                }
                check(sound, "not a state of the screen: " + say);
                bool rest = true;
                for (const auto& atom : now)
                    for (const char* between : {"asked(", "forbidden(", "weighing(", "arriving(", "coming(", "heeded", "look", "free(", "yields(", "stepping(", "unheed"}) rest &= !begins(atom, between);
                check(rest, "left between two rules: " + say);
                if (!sound || !rest) continue;  // no state: nothing is asked in it
                if (!a.taken) check(now == before, "no rule took it and something changed: " + say);

                const bool moved = has(a.said, "moved"), unmoved = has(a.said, "unmoved");
                if (name == "pane_asked") {
                    ++looks;
                    const auto s = shown(was, in_call, parked);
                    const Atoms right = was.of.empty() ? Atoms{"shows_none"} : Atoms{"shows(" + was.of + "," + Size[s.size] + ")", "why(" + s.why + ")"};
                    check(a.taken && a.said == right, "shown otherwise than " + join(right) + ": " + say);
                    check(now == before, "asking what is shown changed something: " + say);
                } else if (name == "step" || (name == "ask_pane" && can == "able" && was.of == about)) {
                    // (9) a step moves what is seen by one, or is not taken; (8) no swipe takes navigation off the screen.
                    const auto way = name == "step" ? about : "forth";
                    ++steps;
                    if (was.of.empty()) {
                        check(!a.taken, "a step with nobody in the pane: " + say);
                        continue;
                    }
                    const auto b = shown(was, in_call, parked).size, s = shown(is, in_call, parked).size;
                    const bool should = moves(way, was, in_call, parked);
                    check(a.taken && moved == should && moved + unmoved + a.kept == 1, std::string(should ? "a step that is not taken" : "a step that should not be taken") + ": " + say);
                    check(is.of == was.of, "a step changed whose the pane is: " + say);
                    if (moved) {
                        ++taken_steps;
                        check(s - b == (way == "larger" || way == "forth" ? 1 : way == "smaller" ? -1 : -b), "a step by more or less than one: " + say);
                        check(!(way == "smaller" && was.kind == "returns" && s == 0), "a swipe took navigation off the screen: " + say);
                        check(way == "smaller" && was.kind == "returns" ? is.wants == was.wants : is.wants != was.wants || is.middle != was.middle, "a step moved nothing: " + say);
                    } else {
                        Atoms a1 = now, b1 = before;  // asking for it again makes it the person's: nothing else
                        if (name == "ask_pane") for (auto* v : {&a1, &b1}) v->erase(std::remove_if(v->begin(), v->end(), [](const auto& x) { return begins(x, "by("); }), v->end());
                        check(a1 == b1, "a step that was not taken changed something: " + say);
                    }
                } else if (name == "turned" || name == "turned_back") {
                    check(a.taken && is.middle == (name == "turned" ? std::max(1, was.middle) : 0), "attention is not where the host said: " + say);
                    check(is.of == was.of && is.wants == was.wants, "attention changed the pane: " + say);
                } else if (name == "view_opened" || name == "view_left") {
                    check(a.taken && is.middle == (name == "view_opened" ? 2 : std::min(1, was.middle)), "an opened view is not where the host said: " + say);
                    check(is.of == was.of && is.wants == was.wants, "a view in the middle changed what the person wants of the pane: " + say);
                } else if (name == "ask_pane") {
                    // 20.11c, for one that has not the pane: every row, and nothing is closed or begun that the table does not say.
                    const auto& app = *std::find_if(apps.begin(), apps.end(), [who = about](const auto& x) { return x.name == who; });
                    const bool allowed = can == "able" && (app.sight != "parked_only" || parked);
                    const auto to = seat(app, was, in_call, parked);
                    const bool in_middle = has(a.said, "in_middle(" + about + ")"), moves_on = has(a.said, "to_middle(" + was.of + ")");
                    check(a.denied == !allowed && in_middle == (allowed && !to.pane) && moves_on == (allowed && to.before), "opened otherwise than the table says: " + say);
                    if (!allowed || !to.pane) {
                        check(now == before, "it did not get the pane and something changed: " + say);
                    } else {
                        ++opened;
                        check(is.of == about && is.wants == 1 && has(now, "by(" + about + ",person)"), "it did not get the pane beside the middle: " + say);
                        check(shown(is, in_call, parked).size == 1, "it was opened and is not seen: " + say);
                        check(was.of.empty() || shown(was, in_call, parked).size == 0 || moves_on, "one that was seen is gone from the screen: " + say);
                    }
                    check(!(was.rank == "first" && shown(was, in_call, parked).size > 0) || (is.of == was.of && shown(is, in_call, parked).size > 0), "navigation lost the pane: " + say);
                    check(app.rank != "unranked" || was.of.empty() || shown(was, in_call, parked).size == 0 || is.of == was.of, "one without a priority took the pane: " + say);
                } else {
                    // (1) what the person wants changes only by the person; attention only by the host's word or a step.
                    check(is.middle == was.middle || (name == "claim_pane" && was.of != is.of && is.middle == std::min(1, was.middle)), "attention changed by itself: " + say);
                    const bool leaves = (name == "close" || name == "gone") && about == was.of;
                    if (name == "claim_pane" && can == "able" && was.of.empty()) check(is.of == about && is.wants == 1, "Nina's application did not get the free pane: " + say);
                    else if (const auto who = std::find_if(apps.begin(), apps.end(), [n = about](const auto& x) { return x.name == n; }); name == "claim_pane" && can == "able" && was.of != about && before_(who->rank, was.rank))
                        check(is.of == about && is.wants == 1 && has(now, "by(" + about + ",nina)") && has(now, "shut(" + was.of + ")") && has(a.said, "to_middle(" + was.of + ")"), "Nina's application has the higher priority and not the pane: " + say);
                    else if (leaves) check(is.of.empty(), "it left and still has the pane: " + say);
                    else check(is.of == was.of && is.wants == was.wants, "the pane changed without the person: " + say);
                    if (name == "claim_pane" && can == "able" && was.of == about) check(a.kept && has(now, "by(" + about + ",nina)"), "Nina's application has the pane and it is not hers now: " + say);
                    if (name == "claim_pane" && can == "able" && !was.of.empty() && was.of != about && is.of == was.of)
                        check(has(now, "up(" + about + ")") || has(now, "docked(" + about + ")"), "Nina's application is nowhere while the pane is taken: " + say);
                }
                if (seen.emplace(join(now), rules.snapshot()).second) todo.push_back(join(now));
            }
        }
    }
    std::printf("%zu states, %zu requests: %zu asked what is shown, %zu steps of which %zu were taken, %zu got the pane; %zu rules fired\n", seen.size(), asked, looks, steps, taken_steps, opened, fired.size());
    check(seen.size() == States, "it was " + std::to_string(States) + " states");
}

int main(int argc, char** argv) try {
    if (argc < 2) return 2;
    walk(argv[1], {Film, Nav, Radio});
    walk(argv[1], {Nav, Auto, Radio});  // two that return: Android Auto beside navigation
    walk(argv[1], {Film, Plain, Radio});  // one that stays and does not say that it gives way: it is not folded away; and has no priority
    walk(argv[1], {Nav, Plain, Other});   // two without a priority, one of which returns: that alone displaces nobody
    if (!bad) std::puts("PASS the pane: in every state one rule at most, a sound screen, shown as defined, a step is one step or none");
    return bad != 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "FAIL %s\n", e.what());
    return 1;
}
