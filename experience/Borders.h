#pragma once

// One scheme for every window (IVX-HMI 20.11b). The screen has at most three side by side: the left one, the middle and
// Nina's. Between them stand two borders, A left of the middle and B right of it, and the layout is where they stand.
// A step moves a border the way the hand goes. Whatever asks for one (two fingers, an arrow, a key, a word) asks here,
// and what may not be is not taken. Plain C++, no Qt, no clock.

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace ivx::experience {

enum class Window { Left, Middle, Nina };  // Nina is her sign too, when she is small
enum class Way { Left, Right };
struct Step {
    Window window;
    Way way;
};

// Their names in a message.
constexpr std::optional<Window> windowOf(std::string_view s) {
    return s == "left" ? std::optional(Window::Left) : s == "middle" ? std::optional(Window::Middle) : s == "nina" ? std::optional(Window::Nina) : std::nullopt;
}
constexpr std::optional<Way> wayOf(std::string_view s) {
    return s == "left" ? std::optional(Way::Left) : s == "right" ? std::optional(Way::Right) : std::nullopt;
}

// Where the borders stand: the left window folded away, in its container, over the middle too; Nina open or small.
struct Stand {
    int left = 0;
    bool nina = true;
    constexpr bool operator==(const Stand& o) const { return left == o.left && nina == o.nina; }
};

// The windows side by side, from edge to edge. One of no width is not there.
struct Space {
    struct Part {
        int x = 0, width = 0;
        constexpr bool operator==(const Part& o) const { return x == o.x && width == o.width; }
    };
    Part left, middle, nina;
};
constexpr Space space(Stand s, int whole, int hers) {
    const int b = s.nina ? whole - hers : whole, a = s.left == 2 ? b : s.left == 1 ? b / 2 : 0;
    return {{0, a}, {a, b - a}, {b, whole - b}};
}

// What the left window can do now, as its own rules have it (Pane.h). `takes`: it is not on the screen, and what is up in the
// middle can stand in it.
struct LeftCan {
    bool larger = false, smaller = false, takes = false;
};

class Borders {
public:
    enum class Move { None, LeftLarger, LeftSmaller, LeftTakes, NinaSmall, NinaOpen };

    // What a step does in this state. Nothing changes by asking.
    Move would(Step step, Stand at, LeftCan can) const {
        const bool right = step.way == Way::Right;
        switch (step.window) {
        case Window::Left:
            if (!at.left) return Move::None;  // nothing of it is on the screen
            if (at.left == 2 && right) return at.nina ? Move::NinaSmall : Move::None;  // it pushes B
            if (at.left == 2 && pushed_ && !at.nina) return Move::NinaOpen;
            return right ? can.larger ? Move::LeftLarger : Move::None : can.smaller ? Move::LeftSmaller : Move::None;
        case Window::Middle:
            if (at.left == 2) return Move::None;  // nor of the middle
            if (!right && at.nina && !at.left && can.takes) return Move::LeftTakes;  // B is where it can be: A comes in
            [[fallthrough]];
        case Window::Nina:
            return right == at.nina ? right ? Move::NinaSmall : Move::NinaOpen : Move::None;
        }
        return Move::None;
    }

    // The person's step. The caller does what it says.
    Move step(Step step, Stand at, LeftCan can) {
        const auto move = would(step, at, can);
        if (move == Move::LeftTakes) return move;  // another's it will be
        if (move == Move::NinaSmall && step.window != Window::Left) pushers_.clear();  // by the person: nobody is left to push
        if (move != Move::None) push(pushed_ = move == Move::NinaSmall && step.window == Window::Left);
        return move;
    }

    // The left window is `who`'s, at this size: a Nina whom it had pushed small comes back with the space, and is small again
    // when it takes it again, another having had it between or not. `held`: something holds it under the size that the person
    // wants, for now.
    Move left(const std::string& who, Stand at, bool held) {
        who_ = who;
        if (at.left == 2 && pushers_.count(who)) return at.nina ? pushed_ = true, Move::NinaSmall : Move::None;
        if (at.left && !held) push(false);
        return std::exchange(pushed_, false) && !at.nina ? Move::NinaOpen : Move::None;
    }

    bool pushed() const { return pushed_; }  // she is small because of the left window and not by the person

private:
    void push(bool so) { so ? void(pushers_.insert(who_)) : void(pushers_.erase(who_)); }
    std::string who_;
    bool pushed_ = false;
    std::set<std::string> pushers_;  // whose size, as the person wants it, is the whole screen
};

}  // namespace ivx::experience
