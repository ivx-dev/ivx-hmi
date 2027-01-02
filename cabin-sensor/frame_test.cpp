#include "Check.h"
#include "MadeUp.h"

#include <algorithm>
#include <cmath>
#include <limits>

using namespace cabin_sensor;
using made_up::Bytes;

namespace {

const std::vector<Point> Two{{-0.5f, 1.25f, 0.1f, -0.4f, 17.3f}, {0.5f, 2.0f, -0.2f, 0.0f, 12.0f}};

bool same(const Frame& f, const std::vector<Point>& points) {
    if (f.points.size() != points.size()) return false;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Point &a = f.points[i], &b = points[i];
        if (a.x != b.x || a.y != b.y || a.z != b.z || a.speed != b.speed) return false;
        if (!a.snr_db || std::fabs(*a.snr_db - *b.snr_db) > 0.01f) return false;
    }
    return true;
}

Bytes operator+(Bytes a, const Bytes& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

std::vector<Frame> decode(FrameDecoder& d, const Bytes& b) { return d.feed(b.data(), b.size()); }

// The bad one is dropped, counted, and costs neither the one before it nor the one after it.
void dropped(const char* what, const Bytes& bad) {
    FrameDecoder d;
    const auto f = decode(d, made_up::frame(1, Two) + bad + made_up::frame(3, Two));
    if (f.size() != 2 || f[0].number != 1 || f[1].number != 3 || !same(f[1], Two) || !d.broken()) {
        std::printf("FAIL %s: %zu frames, %llu broken\n", what, f.size(), static_cast<unsigned long long>(d.broken()));
        ++failed;
    }
}

void whole() {
    // Byte by byte as it is on the wire, without MadeUp.h: one point (1.0, 2.0, -0.5), 0.25 m/s, 20.0 dB over 51.2 dB.
    const Bytes wire{2, 1, 4, 3, 6, 5, 8, 7, 0, 0, 6, 3, 96, 0, 0, 0, 0x43, 0x18, 0x0A, 0, 9, 0, 0, 0, 1, 2, 3, 4,
                     1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0,
                     1, 0, 0, 0, 16, 0, 0, 0, 0, 0, 0x80, 0x3F, 0, 0, 0, 0x40, 0, 0, 0, 0xBF, 0, 0, 0x80, 0x3E,
                     7, 0, 0, 0, 4, 0, 0, 0, 200, 0, 0, 2,
                     0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(wire.size() == 96);
    FrameDecoder d;
    auto f = decode(d, wire);
    CHECK(f.size() == 1 && f[0].number == 9 && same(f[0], {{1.0f, 2.0f, -0.5f, 0.25f, 20.0f}}));
    CHECK(d.waiting() == 0);

    f = decode(d, made_up::frame(10, std::vector<Point>{}));  // nobody there is a frame too
    CHECK(f.size() == 1 && f[0].points.empty());
    f = decode(d, made_up::frame(11, 0, {}));  // and so is one with no block
    CHECK(f.size() == 1 && f[0].points.empty());
    f = decode(d, made_up::frame(12, 2, {made_up::points_block(Two)}));  // no block 7
    CHECK(f.size() == 1 && f[0].points.size() == 2 && !f[0].points[0].snr_db);
    f = decode(d, made_up::frame(13, 2, {made_up::side_block(Two), made_up::points_block(Two)}));
    CHECK(f.size() == 1 && same(f[0], Two));
    f = decode(d, made_up::frame(14, 2, {{2, Bytes(256, 9)}, made_up::points_block(Two), {900, Bytes(13, 1)}, made_up::side_block(Two), {6, {}}}));
    CHECK(f.size() == 1 && same(f[0], Two));  // unknown blocks are skipped
    f = decode(d, made_up::frame(15, std::vector<Point>(1000, Two[0])));
    CHECK(f.size() == 1 && f[0].points.size() == 1000);
    CHECK(d.broken() == 0);
}

void cut_and_joined() {
    const Bytes stream = Bytes{7, 7, 2, 1, 4} + made_up::frame(1, Two) + made_up::frame(2, std::vector<Point>{}) + Bytes{2, 1, 2} + made_up::frame(3, Two);
    for (std::size_t piece = 1; piece <= stream.size(); ++piece) {
        FrameDecoder d;
        std::vector<Frame> all;
        for (std::size_t at = 0; at < stream.size(); at += piece)
            for (auto& f : d.feed(stream.data() + at, std::min(piece, stream.size() - at))) all.push_back(f);
        CHECK(all.size() == 3 && same(all[0], Two) && all[1].points.empty() && same(all[2], Two) && d.broken() == 0);
    }
}

void broken() {
    const Bytes good = made_up::frame(2, Two);
    // Cut anywhere: every length that leaves the start whole. (One to three bytes short: a whole frame.)
    for (std::size_t n = 8; n + 4 <= good.size(); ++n) dropped("cut", Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n)));
    for (std::size_t n = good.size() - 3; n < good.size(); ++n) {
        FrameDecoder d;
        const auto f = decode(d, Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n)) + made_up::frame(3, Two));
        // The clearness of the last point may be wrong then, its place is not.
        CHECK(f.size() == 2 && f[0].points.size() == 2 && f[0].points[1].y == Two[1].y && same(f[1], Two));
    }
    // The frame's own length.
    for (const std::uint32_t lie : {0u, 32u, 64u, 96u, 160u, 192u, 224u, 12345u * 32, 20000u / 32 * 32, 0xFFFFFFFFu, 0xFFFFFFE0u}) {
        if (lie == good.size()) continue;
        Bytes b = good;
        made_up::set(b, 12, lie);
        dropped("length of the frame", b);
    }
    // A block's.
    for (const std::uint32_t lie : {0u, 1u, 16u, 31u, 33u, 48u, 4096u, 0x7FFFFFFFu, 0xFFFFFFF8u, 0xFFFFFFFFu}) {
        for (const std::size_t at : {std::size_t(44), std::size_t(44 + 32 + 8)}) {
            if (at > 44 && lie == 8) continue;
            Bytes b = good;
            made_up::set(b, at, lie);
            dropped("length of a block", b);
        }
    }
    for (const std::uint32_t lie : {0u, 1u, 3u, 0xFFFFFFFFu}) {
        Bytes b = good;
        made_up::set(b, 28, lie);
        dropped("number of points", b);
    }
    for (const std::uint32_t lie : {0u, 3u, 9u, 33u, 0xFFFFFFFFu}) {
        Bytes b = good;
        made_up::set(b, 32, lie);
        dropped("number of blocks", b);
    }
    {   // One block too few, where the other fits into the padding: not to be seen, and the points are right.
        Bytes b = good;
        made_up::set(b, 32, 1);
        FrameDecoder d;
        const auto f = decode(d, b);
        CHECK(f.size() == 1 && f[0].points.size() == 2 && f[0].points[1].y == Two[1].y && !f[0].points[0].snr_db);
    }
    for (const float v : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), 1e9f}) {
        auto points = Two;
        points[1].y = v;
        dropped("a point that cannot be", made_up::frame(2, points));
    }
    dropped("points twice", made_up::frame(2, 2, {made_up::points_block(Two), made_up::points_block(Two)}));
    dropped("no points block", made_up::frame(2, 2, {made_up::side_block(Two)}));

    // A length that lies and is not contradicted holds nothing up beyond the next frame.
    FrameDecoder d;
    Bytes b = made_up::frame(1, 0, {{900, Bytes(8, 0)}});
    made_up::set(b, 12, 32000);
    made_up::set(b, 44, 32000 - 48);
    CHECK(decode(d, b).empty());
    CHECK(decode(d, made_up::frame(2, Two)).size() == 1);

    // A noise value that looks like the first bytes of a start, at the very end: the frame counts, and so does the next.
    FrameDecoder ends;
    Bytes side(8, 0);
    Bytes last(24, 0);
    last[22] = 2;
    last[23] = 1;
    auto f = decode(ends, made_up::frame(1, 2, {made_up::points_block(Two), {7, side}, {900, last}}));
    CHECK(f.size() == 1 && f[0].points.size() == 2);
    CHECK(decode(ends, made_up::frame(2, Two)).size() == 1 && ends.broken() == 0);

    Bytes noise(100000, 2);
    CHECK(decode(d, noise).empty() && d.waiting() < 8);
}

}  // namespace

int main() {
    whole();
    cut_and_joined();
    broken();
    if (!failed) std::puts("PASS frames whole, cut, joined and lying");
    return failed != 0;
}
