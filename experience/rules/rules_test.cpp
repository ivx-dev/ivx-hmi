// The rules alone: revisor's scenes (sim/), and every state that three plugins can reach, with every request in it.
//   rules_test IMAGE ENDS SCENE...
#include "Rules.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using ivx::experience::Rules;
using Atoms = Rules::Atoms;

// The kinds of case that no rule takes: the host answers "denied". They are `faded` of a card that is not a glyph (16),
// `gone` of a shut one (12), `rested` of one that is not up (24), and with no card up `dock_asked` (4) and, at Home,
// `close_asked` (6). Another number is a rule that was forgotten, or one more that is there: look which (they are
// printed), then write the number here.
constexpr size_t NoRule = 62;

static int bad = 0;
static void check(bool ok, const std::string& what) {
    if (!ok) ++bad, std::fprintf(stderr, "FAIL %s\n", what.c_str());
}
static std::string join(const Atoms& atoms) {
    std::string s;
    for (const auto& a : atoms) s += (s.empty() ? "" : " ") + a;
    return s;
}
static bool begins(const std::string& s, const std::string& with) { return s.rfind(with, 0) == 0; }

// A scene as the Metis shell takes it: `member feature a b`, `do +atom`, `run`. Its end is a line of ENDS.
static std::string scene(const std::string& image, const char* path) {
    Rules rules(image);
    std::ifstream file(path);
    std::string line, fired;
    Atoms put;
    while (std::getline(file, line)) {
        std::istringstream words(line);
        std::string word, name;
        words >> word;
        if (word == "member") for (words >> name; words >> name;) rules.arrives(name);
        else if (word == "do") words >> name, put.push_back(name);
        else if (word == "run") {
            check(!put.empty(), std::string(path) + ": nothing asked");
            const auto request = put.back().substr(1);  // the request is the last before `run`
            put.pop_back();
            rules.put(put);
            put.clear();
            fired += (fired.empty() ? "" : " ") + join(rules.ask(request, {}).fired);
        }
    }
    return fired + " -> " + join(rules.state());
}

static void walk(const std::string& image) {
    const Atoms plugins{"radio", "weather", "hvac"};
    Rules rules(image);
    for (const auto& p : plugins) rules.arrives(p);
    rules.put({"+front(home)"});
    std::map<std::string, std::string> seen{{join(rules.state()), rules.snapshot()}};
    Atoms todo{seen.begin()->first};
    std::set<std::string> left;
    size_t asked = 0;
    while (!todo.empty()) {
        const auto at = todo.back();
        todo.pop_back();
        for (const std::string call : {"call", "no_call"}) for (const std::string can : {"able", "unable"}) {
            struct Ask {
                std::string name, p;  // the request, the plugin it is about
                Atoms readings;       // what goes with it, beside the call
            };
            std::vector<Ask> requests;
            for (const auto& p : plugins) {
                for (const char* r : {"ask", "switch", "close", "rested", "faded", "gone"}) requests.push_back({r, p, {can + "(" + p + ")"}});
                for (const char* settings : {"at_settings", "not_at_settings"}) requests.push_back({"claim", p, {can + "(" + p + ")", settings}});
            }
            if (can == "able") {  // of what is about no plugin: once
                for (const char* r : {"home_asked", "settings_asked", "dock_asked", "dials_asked"}) requests.push_back({r, "", {}});
                for (const char* car : {"parked", "ready", "driving", "not_known"}) requests.push_back({"typing_asked", "", {std::string("car_is(") + car + ")"}});
                requests.push_back({"close_asked", "", {"was_none"}});
                for (const auto& p : plugins) requests.push_back({"close_asked", p, {"was(" + p + ")"}});
            }
            for (const auto& [name, p, with] : requests) {
                rules.restore(seen.at(at));
                const bool about = !p.empty() && name != "close_asked";
                const auto request = about ? name + "(" + p + ")" : name;
                Atoms readings{call};
                readings.insert(readings.end(), with.begin(), with.end());
                const auto a = rules.ask(request, readings);
                const auto now = rules.state();
                const auto say = request + ", " + join(readings) + ", in " + at + " -> " + join(now);
                ++asked;
                check(a.could <= 1, "more than one rule can take " + say);
                const auto n = [&](const std::string& atom) { return std::count(now.begin(), now.end(), atom); };
                size_t up = 0, front = 0;
                for (const auto& atom : now) up += begins(atom, "up("), front += begins(atom, "front(");
                bool sound = front == 1 && up <= 1 && size_t(n("front(card)")) == up;
                for (const auto& q : plugins) {
                    const auto shut = n("shut(" + q + ")"), by = n("by(" + q + ",nina)") + n("by(" + q + ",person)");
                    sound &= shut + n("docked(" + q + ")") + n("up(" + q + ")") == 1 && by == 1 - shut;
                }
                check(sound, "not a state of the screen: " + say);
                if (!a.taken) {
                    check(join(now) == at, "no rule took it and something changed: " + say);
                    const auto is = p.empty() ? "" : at.find("shut(" + p) != std::string::npos ? " shut" : at.find("up(" + p) != std::string::npos ? " up" : " docked";
                    const auto from = at.find("front(");
                    left.insert(name + (name == "close_asked" ? std::string(p.empty() ? ", none was up before" : ", what was up before is") : "") + is + ", " + at.substr(from, at.find(')', from) - from + 1) + ", " + call + (about ? ", " + can : ""));
                }
                if (seen.emplace(join(now), rules.snapshot()).second) todo.push_back(join(now));
            }
        }
    }
    std::printf("%zu states, %zu requests, %zu kinds that no rule takes\n", seen.size(), asked, left.size());
    if (left.size() != NoRule) {
        for (const auto& l : left) std::fprintf(stderr, "  no rule: %s\n", l.c_str());
        check(false, "it was " + std::to_string(NoRule) + " kinds that no rule takes");
    }
    check(seen.size() == 108, "it was 108 states");
}

int main(int argc, char** argv) try {
    if (argc < 4) return 2;
    std::ifstream ends(argv[2]);
    for (int i = 3; i < argc; ++i) {
        const std::string path = argv[i], name = path.substr(path.rfind('/') + 1);
        std::string expected;
        std::getline(ends, expected);
        const auto got = name.substr(0, name.rfind('.')) + ": " + scene(argv[1], argv[i]);
        check(got == expected, "a scene ends otherwise\n  was " + expected + "\n  now " + got);
    }
    std::string more;
    check(!std::getline(ends, more), "a scene is missing: " + more);
    std::printf("%d scenes\n", argc - 3);
    walk(argv[1]);
    if (!bad) std::puts("PASS the rules: the scenes, and in every state one rule at most and a sound screen after it");
    return bad != 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "FAIL %s\n", e.what());
    return 1;
}
