// Any bytes at all, as the data port might hand them on: whole and in pieces they give the same frames, what waits stays
// small, and the places come to some state. Nothing is read past the input (fuzz-sanitizers.sh sees to that; here each input
// is in a block of its own size).
#include "Radar.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace cabin_sensor;

#define MUST(what) ((what) ? void() : (std::fprintf(stderr, "FAIL %s\n", #what), std::abort()))

std::uint64_t whole_frames = 0;  // that the decoder took, for fuzz_main.cpp to know its inputs were not all refused

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* input, std::size_t size) {
    const std::unique_ptr<std::uint8_t[]> bytes(new std::uint8_t[size]);
    for (std::size_t i = 0; i < size; ++i) bytes[i] = input[i];

    FrameDecoder once;
    const auto all = once.feed(bytes.get(), size);
    MUST(once.waiting() <= FrameDecoder::MaxFrame);
    whole_frames += all.size();

    static const Settings settings = [] {
        Settings s;
        s.places = {{1, -300, 0, -300, 300, -300, 300}, {2, 0, 300, -300, 300, -300, 300}};
        return s;
    }();
    Radar radar(settings);
    FrameDecoder pieces;
    std::size_t at = 0, n = 0;
    Time now{};
    std::uint32_t step = size ? bytes[size - 1] : 1;
    while (at < size) {
        step = step * 1103515245 + 12345;
        const std::size_t part = std::min<std::size_t>(size - at, 1 + (step >> 16) % 97);
        for (const Frame& f : pieces.feed(bytes.get() + at, part)) {
            MUST(n < all.size() && f.number == all[n].number && f.points.size() == all[n].points.size());
            ++n;
        }
        radar.bytes(bytes.get() + at, part, now);
        now += std::chrono::milliseconds(step % 400);
        const People people = radar.people(now);
        for (const Place& p : people.places) MUST(people.well || p.seen == Seen::NotKnown);
        at += part;
    }
    MUST(n == all.size() && pieces.broken() == once.broken() && pieces.waiting() == once.waiting());
    return 0;
}
