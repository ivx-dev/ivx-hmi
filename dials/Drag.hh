// Two fingers for a person who has one mouse (README.md): Ctrl held and the left button dragged. What the mouse did goes in,
// what the two fingers do comes out; the devices are standin.cc's.
#pragma once

#include <algorithm>
#include <cstdlib>
#include <utility>
#include <vector>

namespace system_dials {

class Drag {
public:
    static constexpr int Width = 1280, Height = 400;  // the emulator's screen
    static constexpr int Apart = 110;                 // the second finger, below the first or above it
    static constexpr int Meant = 12;                  // a click with Ctrl is no touch: a drag begins here

    struct Frame {
        bool down;
        std::pair<int, int> fingers[2];
    };

    // Ctrl and no other such key.
    void ctrl(bool held) { ctrl_ = held; }

    // Whether the mouse is the fingers' and nobody else's. It changes hands with its button up only, so that nobody
    // is left with half a click.
    bool taken() {
        if (!button_) taken_ = ctrl_;
        return taken_;
    }

    bool down() const { return down_; }

    // The mouse after one report: the frames that the fingers' screen says.
    std::vector<Frame> report(int x, int y, bool button) {
        const bool pressed = button && !button_;
        button_ = button;
        if (!taken_) return {};
        if (pressed) from_ = {x, y};
        std::vector<Frame> out;
        if (button && !down_ && std::max(std::abs(x - from_.first), std::abs(y - from_.second)) >= Meant) {
            down_ = true;
            out.push_back(at(from_.first, from_.second));
        }
        if (down_) out.push_back(at(x, y));
        if (down_ && !button) {
            down_ = false;
            out.push_back({false, {}});
        }
        return out;
    }

    // What the mouse did is not known: the fingers are lifted.
    std::vector<Frame> lost() {
        button_ = false;
        return std::exchange(down_, false) ? std::vector<Frame>{{false, {}}} : std::vector<Frame>{};
    }

private:
    Frame at(int x, int y) const {
        const int other = y + (from_.second < Height / 2 ? Apart : -Apart);
        return {true, {{std::clamp(x, 0, Width - 1), std::clamp(y, 0, Height - 1)}, {std::clamp(x, 0, Width - 1), std::clamp(other, 0, Height - 1)}}};
    }

    std::pair<int, int> from_;
    bool ctrl_ = false, taken_ = false, button_ = false, down_ = false;
};

}  // namespace system_dials
