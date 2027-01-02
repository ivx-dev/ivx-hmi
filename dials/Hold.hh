// The stand-in's moves kept back for a while (README.md), for a test of what a late one does (VAL-IT01). A move is kept whole
// and sent as it was made: when it was made stays what it says.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <fstream>

namespace system_dials {

// The milliseconds the file says, at most a minute; no file, or no number in it: 0, nothing is kept back.
inline uint64_t holdMs(const char* file) {
    long long ms = 0;
    if (file) std::ifstream(file) >> ms;
    return uint64_t(std::clamp(ms, 0LL, 60000LL));
}

template <class Move>
class Hold {
public:
    // False: it is not kept, and is the caller's to send now. Behind a move that is kept every other is kept too, so that none
    // gets ahead of one made before it.
    bool keep(const Move& move, uint64_t now, uint64_t ms) {
        if (!ms && held_.empty()) return false;
        held_.push_back({std::max(now + ms, held_.empty() ? 0 : held_.back().due), move});
        return true;
    }

    // Every move whose time has come, the oldest first.
    template <class Send>
    void due(uint64_t now, Send send) {
        for (; !held_.empty() && held_.front().due <= now; held_.pop_front()) send(held_.front().move);
    }

    // Milliseconds until the next one's time; -1: nothing is kept.
    int wait(uint64_t now) const { return held_.empty() ? -1 : int(held_.front().due > now ? held_.front().due - now : 0); }

private:
    struct Held {
        uint64_t due;
        Move move;
    };
    std::deque<Held> held_;
};

}  // namespace system_dials
