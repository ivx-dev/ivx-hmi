// fuzz.cpp on 300000 inputs, always the same: a third at random, a third of frames with some bytes changed, a third of frames
// with pieces taken out, doubled or put elsewhere. The pinned GCC has neither libFuzzer nor sanitizers.
#include "MadeUp.h"

#include <algorithm>
#include <cstdio>
#include <random>

using cabin_sensor::made_up::Bytes;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t*, std::size_t);
extern std::uint64_t whole_frames;

int main() {
    std::mt19937 random(42);
    const auto below = [&](std::size_t n) { return static_cast<std::size_t>(random() % n); };
    const std::uint32_t lies[] = {0, 1, 7, 8, 31, 32, 40, 64, 0x7FFF, 0x8000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFF8, 0xFFFFFFFF};
    for (int run = 0; run < 300000; ++run) {
        Bytes b;
        if (run % 3 == 0) {
            b.resize(below(401));
            for (auto& c : b) c = static_cast<std::uint8_t>(random());
            if (b.size() > 8 && run % 2) {
                const Bytes start = cabin_sensor::made_up::frame(0, 0, {});
                std::copy(start.begin(), start.begin() + 8, b.begin());
            }
        } else {
            for (std::size_t i = 1 + below(4); i > 0; --i) {
                std::vector<cabin_sensor::Point> points(below(6), {0.5f, 1, 0, 0.3f, 20.f});
                const Bytes f = cabin_sensor::made_up::frame(static_cast<std::uint32_t>(i), points);
                b.insert(b.end(), f.begin(), f.end());
            }
            for (std::size_t i = below(4); i > 0; --i) {
                if (run % 3 == 1) {
                    if (below(2)) b[below(b.size())] = static_cast<std::uint8_t>(random());
                    else cabin_sensor::made_up::set(b, below(b.size() / 4) * 4, lies[below(std::size(lies))]);
                } else {
                    const std::size_t from = below(b.size()), n = std::min(b.size() - from, 1 + below(60));
                    const auto first = b.begin() + static_cast<std::ptrdiff_t>(from);
                    const Bytes piece(first, first + static_cast<std::ptrdiff_t>(n));
                    if (below(3)) b.erase(first, first + static_cast<std::ptrdiff_t>(n));
                    if (below(2)) b.insert(b.begin() + static_cast<std::ptrdiff_t>(below(b.size() + 1)), piece.begin(), piece.end());
                    if (b.size() < 8) break;
                }
            }
        }
        LLVMFuzzerTestOneInput(b.data(), b.size());
    }
    std::printf("PASS 300000 inputs, %llu whole frames in them\n", static_cast<unsigned long long>(whole_frames));
    return whole_frames < 100000;
}
