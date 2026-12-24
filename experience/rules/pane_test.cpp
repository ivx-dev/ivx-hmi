// The left pane's rules alone (ivx-docs HMI 20.11a): every state that three applications can reach, with every request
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

// How many states three applications reach. Another number: look what changed, then write it here.
constexpr size_t States = 1296;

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
    std::string name, kind, sight;
};
static const std::vector<App> apps{{"film", "stays", "parked_only"}, {"nav", "returns", "anytime"}, {"radio", "stays", "anytime"}};

// The pane as the state has it.
struct Pane {
    std::string of, kind, sight;  // nobody's: of is empty
    int wants = -1;               // 0 folded, 1 beside the middle, 2 over it
    bool attending = false;
};
static const char* const Size[] = {"folded", "beside", "over"};
static Pane pane(const Atoms& state) {
    Pane p;
    for (const auto& a : state) {
        if (begins(a, "pane(")) {
            const auto c1 = a.find(','), c2 = a.find(',', c1 + 1);
            p.of = a.substr(5, c1 - 5), p.kind = a.substr(c1 + 1, c2 - c1 - 1), p.sight = a.substr(c2 + 1, a.size() - c2 - 2);
        }
        for (int s = 0; s < 3; ++s) if (a == std::string("wants(") + Size[s] + ")") p.wants = s;
        p.attending |= a == "attending";
    }
    return p;
}

// WHAT THE PANE SHOWS, from 20.11a: the least of what the person wants and what the living causes allow. A picture
// that may not be shown: nothing. A call, or the person's attention in the middle: beside the middle at most.
struct Shown {
    int size = -1;
    std::string why;
};
static Shown shown(const Pane& p, bool call, bool parked) {
    if (p.of.empty()) return {};
    if (p.sight == "parked_only" && !parked) return {0, "barred"};
    if (p.wants == 2 && call) return {1, "in_call"};
    if (p.wants == 2 && p.attending) return {1, "attention"};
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

int main(int argc, char** argv) try {
    if (argc < 2) return 2;
    Rules rules(argv[1]);
    for (const auto& a : apps) rules.arrives(a.name);
    rules.put({"+front(home)", "+pane_none", "+not_attending"});
    std::map<std::string, std::string> seen{{join(rules.state()), rules.snapshot()}};
    Atoms todo{seen.begin()->first};
    size_t asked = 0, steps = 0, taken_steps = 0, looks = 0;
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
                for (const char* car : {"parked", "driving"}) requests.push_back({"ask_pane", a.name, {able, "kind_is(" + a.kind + ")", "sight_is(" + a.sight + ")", std::string("car_is(") + car + ")"}});
                for (const char* settings : {"at_settings", "not_at_settings"}) {
                    requests.push_back({"claim", a.name, {able, settings}});
                    requests.push_back({"claim_pane", a.name, {able, settings, "kind_is(" + a.kind + ")", "sight_is(" + a.sight + ")"}});
                }
            }
            if (can == "able") {  // of what is about no application: once
                for (const char* r : {"home_asked", "settings_asked", "dock_asked", "turned", "turned_back"}) requests.push_back({r, "", {}});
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
                bool sound = front == 1 && up <= 1 && size_t(n("front(card)")) == up && panes + n("pane_none") == 1 && wants == panes && n("attending") + n("not_attending") == 1;
                for (const auto& q : apps) {
                    const auto shut = n("shut(" + q.name + ")"), by = n("by(" + q.name + ",nina)") + n("by(" + q.name + ",person)");
                    sound &= shut + n("docked(" + q.name + ")") + n("up(" + q.name + ")") + (is.of == q.name) == 1 && by == 1 - shut;
                }
                check(sound, "not a state of the screen: " + say);
                bool rest = true;
                for (const auto& atom : now)
                    for (const char* between : {"coming(", "look", "free(", "stepping(", "unheed"}) rest &= !begins(atom, between);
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
                        check(way == "smaller" && was.kind == "returns" ? is.wants == was.wants : is.wants != was.wants || is.attending != was.attending, "a step moved nothing: " + say);
                    } else {
                        Atoms a1 = now, b1 = before;  // asking for it again makes it the person's: nothing else
                        if (name == "ask_pane") for (auto* v : {&a1, &b1}) v->erase(std::remove_if(v->begin(), v->end(), [](const auto& x) { return begins(x, "by("); }), v->end());
                        check(a1 == b1, "a step that was not taken changed something: " + say);
                    }
                } else if (name == "turned" || name == "turned_back") {
                    check(a.taken && is.attending == (name == "turned"), "attention is not where the host said: " + say);
                    check(is.of == was.of && is.wants == was.wants, "attention changed the pane: " + say);
                } else {
                    // (1) what the person wants changes only by the person; attention only by the host's word or a step.
                    check(is.attending == was.attending, "attention changed by itself: " + say);
                    const bool leaves = (name == "close" || name == "gone") && about == was.of;
                    if (name == "ask_pane" && can == "able") check(is.of == about && is.wants == 1, "the person's application did not get the pane beside the middle: " + say);
                    else if (name == "claim_pane" && can == "able" && was.of.empty()) check(is.of == about && is.wants == 1, "Nina's application did not get the free pane: " + say);
                    else if (leaves) check(is.of.empty(), "it left and still has the pane: " + say);
                    else check(is.of == was.of && is.wants == was.wants, "the pane changed without the person: " + say);
                    if (name == "claim_pane" && can == "able" && was.of == about) check(a.kept && has(now, "by(" + about + ",nina)"), "Nina's application has the pane and it is not hers now: " + say);
                    if (name == "claim_pane" && can == "able" && !was.of.empty() && was.of != about)
                        check(has(now, "up(" + about + ")") || has(now, "docked(" + about + ")"), "Nina's application is nowhere while the pane is taken: " + say);
                }
                if (seen.emplace(join(now), rules.snapshot()).second) todo.push_back(join(now));
            }
        }
    }
    std::printf("%zu states, %zu requests: %zu asked what is shown, %zu steps of which %zu were taken; %zu rules fired\n", seen.size(), asked, looks, steps, taken_steps, fired.size());
    check(seen.size() == States, "it was " + std::to_string(States) + " states");
    if (!bad) std::puts("PASS the pane: in every state one rule at most, a sound screen, shown as defined, a step is one step or none");
    return bad != 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "FAIL %s\n", e.what());
    return 1;
}
