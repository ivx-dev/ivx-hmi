// The two borders (IVX-HMI 20.11b), over all states and all steps. What a step does is written out once more below, as the
// design's table has it, and is not taken from Borders.h.
#include "Borders.h"

#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

using namespace ivx::experience;
using Move = Borders::Move;

static int bad = 0;
#define CHECK(what) ((what) ? void() : (std::printf("FAIL line %d: %s; %s\n", __LINE__, #what, here.c_str()), void(++bad)))

// The screen with its left window's kind: navigation returns, and no swipe takes it off the screen.
struct Screen {
    Stand at;
    bool returns = false, wide = true;  // wide: nothing keeps the left window from the middle's place (a call does)
    Borders borders;

    LeftCan can() const { return {at.left < 2 && wide, at.left == 2 || (at.left == 1 && !returns)}; }
    bool step(Step s) {
        const auto move = borders.step(s, at, can());
        put(move);
        if (move == Move::LeftLarger || move == Move::LeftSmaller) put(borders.left("p", at, false));
        return move != Move::None;
    }
    void put(Move m) {
        if (m == Move::LeftLarger) ++at.left;
        if (m == Move::LeftSmaller) --at.left;
        if (m == Move::NinaSmall) at.nina = false;
        if (m == Move::NinaOpen) at.nina = true;
    }
    auto key() const { return std::tuple(at.left, at.nina, borders.pushed()); }
    std::string say() const { return "left " + std::to_string(at.left) + (at.nina ? ", Nina open" : borders.pushed() ? ", Nina pushed small" : ", Nina small") + (returns ? ", navigation" : "") + (wide ? "" : ", in a call"); }
};

int main() {
    std::string here;
    // The table of the rectangles.
    const std::map<std::pair<int, bool>, std::tuple<int, int, int>> table{{{0, true}, {0, 960, 320}}, {{0, false}, {0, 1280, 0}}, {{1, true}, {480, 480, 320}},
                                                                         {{1, false}, {640, 640, 0}}, {{2, true}, {960, 0, 320}}, {{2, false}, {1280, 0, 0}}};
    for (const auto& [at, widths] : table) {
        const auto s = space({at.first, at.second}, 1280, 320);
        CHECK(std::tuple(s.left.width, s.middle.width, s.nina.width) == widths);
        CHECK(s.left.x == 0 && s.middle.x == s.left.width && s.nina.x == s.middle.x + s.middle.width && s.nina.x + s.nina.width == 1280);
    }

    {   // A screen of 1920: Nina's quarter is 480, and the other two share the rest.
        const auto s = space({1, true}, 1920, 480);
        CHECK(std::tuple(s.left.width, s.middle.width, s.nina.x, s.nina.width) == std::tuple(720, 720, 1440, 480));
    }

    for (int left = 0; left <= 2; ++left) for (const bool nina : {true, false}) for (const bool takes : {true, false}) {
        // What is up in the middle goes to the left window: by a step left on it, where Nina is open and nothing is at the left.
        Borders borders;
        const Step step{Window::Middle, Way::Left};
        const bool goes = left == 0 && nina && takes;
        here = "left " + std::to_string(left) + (nina ? ", Nina open" : ", Nina small") + (takes ? ", it can stand there" : "");
        CHECK((borders.would(step, {left, nina}, {false, false, takes}) == Move::LeftTakes) == goes);
        CHECK((borders.step(step, {left, nina}, {false, false, takes}) == Move::LeftTakes) == goes);
        CHECK(borders.would({Window::Middle, Way::Right}, {left, nina}, {false, false, takes}) != Move::LeftTakes);
        CHECK(borders.would({Window::Nina, Way::Left}, {left, nina}, {false, false, takes}) != Move::LeftTakes);
    }

    const std::vector<Step> steps{{Window::Left, Way::Left}, {Window::Left, Way::Right}, {Window::Middle, Way::Left}, {Window::Middle, Way::Right}, {Window::Nina, Way::Left}, {Window::Nina, Way::Right}};
    size_t states = 0, taken = 0;
    for (const bool returns : {false, true}) for (const bool wide : {true, false}) {
        // Every state that can be come to from where an application has just been opened, or from none.
        std::map<std::tuple<int, bool, bool>, Screen> seen;
        std::map<std::tuple<int, bool, bool>, std::set<std::tuple<int, bool, bool>>> to;
        std::vector<Screen> todo;
        for (int left = 0; left <= 1; ++left) todo.push_back({{left, true}, returns, wide, {}});
        while (!todo.empty()) {
            const auto was = todo.back();
            todo.pop_back();
            if (!seen.emplace(was.key(), was).second) continue;
            ++states;
            here = was.say();
            // Nina and Home can be come to: what is not on the screen is brought by steps, or has its sign.
            CHECK(was.at.nina || Screen(was).step({Window::Nina, Way::Left}));
            for (const auto& s : steps) {
                Screen is = was;
                const bool moved = is.step(s);
                const int by = s.way == Way::Right ? 1 : -1;
                here = was.say() + ", step(" + (s.window == Window::Left ? "left" : s.window == Window::Middle ? "middle" : "nina") + (by > 0 ? ", right)" : ", left)") + " -> " + is.say();
                // The design's table, as the place of the borders: A counts 0 1 2, B is at the edge or not.
                Stand want = was.at;
                const bool there = s.window == Window::Left ? was.at.left > 0 : s.window == Window::Middle ? was.at.left < 2 : true;
                if (there && s.window == Window::Left) {
                    if (by > 0) was.at.left == 2 ? want.nina = false : want.left += wide;
                    else if (was.at.left == 2 && was.borders.pushed()) want.nina = true;
                    else if (!(returns && was.at.left == 1)) --want.left;
                } else if (there) {
                    want.nina = by < 0;
                }
                CHECK(is.at == want);
                CHECK(moved == !(is.at == was.at));
                taken += moved;
                CHECK((is.at.left != was.at.left) + (is.at.nina != was.at.nina) <= 1);  // one border, one step
                CHECK(!(returns && was.at.left && !is.at.left));                        // navigation stays on the screen
                CHECK(is.at.left <= 2 && is.at.left >= 0);
                if (!moved) { CHECK(is.key() == was.key()); continue; }
                // Its border went the way of the hand.
                const auto a = space(was.at, 1280, 320), b = space(is.at, 1280, 320);
                const int went = is.at.nina != was.at.nina ? b.nina.x - a.nina.x : b.middle.x - a.middle.x;
                CHECK(went * by > 0);
                // The opposite leads back, on the same window; a window folded away has no place for a finger.
                if (is.at.left || s.window != Window::Left) {
                    Screen back = is;
                    CHECK(back.step({s.window, by > 0 ? Way::Left : Way::Right}));
                    CHECK(back.at == was.at);
                }
                to[was.key()].insert(is.key());
                todo.push_back(is);
            }
        }
        // By steps alone, from every state with a left window to every other; the folded one comes back by its tab.
        for (auto& [from, screen] : seen) {
            if (!std::get<0>(from)) to[from].insert({1, std::get<1>(from), false});
            (void)screen;
        }
        for (const auto& [from, start] : seen) {
            std::set<std::tuple<int, bool, bool>> met{from};
            std::vector<std::tuple<int, bool, bool>> go{from};
            while (!go.empty()) {
                const auto at = go.back();
                go.pop_back();
                for (const auto& next : to[at]) if (met.insert(next).second) go.push_back(next);
            }
            here = "from " + start.say();
            for (const auto& [other, end] : seen) if (std::get<0>(other) || !returns) { here = "from " + start.say() + " to " + end.say(); CHECK(met.count(other)); }
        }
    }

    // Pushed small is a cause, and ends with the space; small by the person is not.
    here = "a card comes up while she is pushed small";
    Screen s{{1, true}, false, true, {}};
    CHECK(s.step({Window::Left, Way::Right}) && s.step({Window::Left, Way::Right}) && s.at == (Stand{2, false}));
    s.at.left = 1;
    s.put(s.borders.left("p", s.at, true));  // the card has the middle, for now
    CHECK(s.at == (Stand{1, true}));
    s.at.left = 2;
    s.put(s.borders.left("p", s.at, false));
    CHECK(s.at == (Stand{2, false}) && s.step({Window::Left, Way::Left}) && s.at == (Stand{2, true}));
    here = "the left window ends while she is pushed small";
    CHECK(s.step({Window::Left, Way::Right}));
    s.at.left = 0;
    s.put(s.borders.left("", s.at, false));
    CHECK(s.at == (Stand{0, true}) && !s.borders.pushed());
    here = "another has the left window for a while";
    s = {{1, true}, false, true, {}};
    s.borders.left("p", s.at, false);
    CHECK(s.step({Window::Left, Way::Right}) && s.step({Window::Left, Way::Right}) && s.at == (Stand{2, false}));
    s.at.left = 1;
    s.put(s.borders.left("q", s.at, false));
    CHECK(s.at == (Stand{1, true}));
    s.at.left = 2;
    s.put(s.borders.left("p", s.at, false));
    CHECK(s.at == (Stand{2, false}));
    // The owner's way with her: a swipe to the right on Home, or on an opened card, makes her small, whatever the left window has.
    for (const int left : {0, 1}) {
        here = "a swipe on the middle, left " + std::to_string(left);
        s = {{left, true}, true, true, {}};
        CHECK(s.step({Window::Middle, Way::Right}) && s.at == (Stand{left, false}) && !s.borders.pushed());
        CHECK(!s.step({Window::Middle, Way::Right}) && s.step({Window::Middle, Way::Left}) && s.at == (Stand{left, true}));
    }
    here = "she is small by the person";
    s = {{2, true}, false, true, {}};
    CHECK(s.step({Window::Nina, Way::Right}));
    s.at.left = 1;
    s.put(s.borders.left("p", s.at, false));
    CHECK(s.at == (Stand{1, false}));

    if (!bad) std::printf("PASS the borders: %zu states, %zu steps taken: one border goes the way of the hand, the opposite leads back, nothing overlaps\n", states, taken);
    return bad != 0;
}
