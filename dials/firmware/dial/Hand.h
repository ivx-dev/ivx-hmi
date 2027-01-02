#pragma once
// What a hand does to the dial: the ring's two contacts to notches, the push's to a press, and the moves that wait for the
// line. No board's header belongs here: it is tested on a PC. Ring::edge and Moves::put are called in an interrupt: they
// neither wait nor take memory.
#include "Protocol.h"

namespace ivx::dial {

// Four changes of the two contacts are one notch. Call edge at each change with what both are now.
class Ring {
public:
    Ring(bool a, bool b) : at_(place(a, b)) {}

    // The notch that this change completed, if any.
    std::optional<Kind> edge(bool a, bool b) {
        const int now = place(a, b), step = (now - at_) & 3;
        at_ = now;
        if (!step) return {};
        // Two steps at once: one change was not seen, in a fast turn. It went on the way it was going.
        if (step != 2) way_ = step == 1 ? 1 : -1;
        sum_ += step == 2 ? 2 * way_ : way_;
        if (sum_ > -4 && sum_ < 4) return {};
        const bool forward = sum_ > 0;
        sum_ -= forward ? 4 : -4;
        return forward ? Kind::Forward : Kind::Back;
    }

private:
    // Where in the four steps of a notch: A leads B when it is turned forward.
    static int place(bool a, bool b) { return a ? (b ? 2 : 1) : (b ? 3 : 0); }

    int at_, sum_ = 0, way_ = 0;
};

// The push: its contact bounces, so a change counts when it has held for a while. Call it every few ms.
class Push {
public:
    static constexpr uint32_t Steady = 10;

    // When the press began that is certain now, if any. Letting go is no move.
    std::optional<uint32_t> level(bool down, uint32_t ms) {
        if (down != raw_) raw_ = down, since_ = ms;
        if (raw_ == down_ || ms - since_ < Steady) return {};
        down_ = raw_;
        if (!down_) return {};
        return since_;
    }

private:
    bool raw_ = false, down_ = false;
    uint32_t since_ = 0;
};

// Moves that wait, each with its time. None waits longer than Late; when there are more than fit, the oldest goes.
class Moves {
public:
    struct Move {
        Kind kind;
        uint32_t ms;
    };

    void put(Kind kind, uint32_t ms) {
        all_[(first_ + count_) % Most] = {kind, ms};
        if (count_ < Most) ++count_;
        else first_ = (first_ + 1) % Most;
    }

    std::optional<Move> take(uint32_t now) {
        while (count_) {
            const Move m = all_[first_];
            first_ = (first_ + 1) % Most;
            --count_;
            if (int32_t(now - m.ms) <= Late) return m;
        }
        return {};
    }

private:
    static constexpr unsigned Most = 128;
    Move all_[Most] = {};
    unsigned first_ = 0, count_ = 0;
};

}  // namespace ivx::dial
