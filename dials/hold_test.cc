// The stand-in's held moves (Hold.hh): sent later, in order, and saying when they were made, not when they were sent.
#include "Hold.hh"

#include <cstdio>
#include <string>
#include <vector>

using system_dials::Hold;
using system_dials::holdMs;

static int failed = 0;
#define CHECK(what) ((what) ? void() : (std::printf("FAIL line %d: %s\n", __LINE__, #what), void(++failed)))

struct Move {
    int move;
    uint64_t made_ms;
};

int main() {
    std::vector<Move> sent;
    const auto send = [&](const Move& m) { sent.push_back(m); };
    {
        Hold<Move> h;
        CHECK(!h.keep({1, 1000}, 1000, 0) && h.wait(1000) == -1);  // as without it
        CHECK(h.keep({1, 1000}, 1000, 500) && h.keep({2, 1100}, 1100, 500) && h.wait(1200) == 300);
        h.due(1499, send);
        CHECK(sent.empty());
        h.due(1500, send);
        CHECK(sent.size() == 1 && sent[0].move == 1 && sent[0].made_ms == 1000);
        CHECK(h.keep({3, 1550}, 1550, 0));  // the hold is off, yet it does not get ahead of the second
        h.due(9000, send);
        CHECK(sent.size() == 3 && sent[1].move == 2 && sent[1].made_ms == 1100 && sent[2].move == 3 && sent[2].made_ms == 1550);
        CHECK(h.wait(9000) == -1 && !h.keep({4, 9000}, 9000, 0));
    }
    {
        const std::string file = "hold_test.ms";
        const auto says = [&](const char* what) {
            std::ofstream(file) << what;
            return holdMs(file.c_str());
        };
        CHECK(says("1500\n") == 1500 && says("0") == 0 && says("") == 0 && says("soon") == 0 && says("-5") == 0 && says("999999999") == 60000);
        std::remove(file.c_str());
        CHECK(holdMs(file.c_str()) == 0 && holdMs(nullptr) == 0);
    }
    if (!failed) std::puts("PASS a held move is sent later, in its turn, with the time it was made");
    return failed;
}
