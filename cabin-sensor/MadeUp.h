// Frames that no radar sent, for the tests and the player.
#pragma once

#include "Frame.h"

#include <cstring>

namespace cabin_sensor::made_up {

using Bytes = std::vector<std::uint8_t>;

inline void put(Bytes& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> 8 * i));
}
inline void put(Bytes& out, float v) {
    std::uint32_t bits;
    std::memcpy(&bits, &v, sizeof bits);
    put(out, bits);
}
inline void set(Bytes& out, std::size_t at, std::uint32_t v) {
    for (std::size_t i = 0; i < 4; ++i) out[at + i] = static_cast<std::uint8_t>(v >> 8 * i);
}

struct Block {
    std::uint32_t type;
    Bytes body;
};

inline Bytes frame(std::uint32_t number, std::uint32_t points, const std::vector<Block>& blocks) {
    Bytes out{2, 1, 4, 3, 6, 5, 8, 7};
    put(out, 0x03060000u);  // a version
    put(out, 0u);           // the length: below
    put(out, 0xA1843u);     // the platform
    put(out, number);
    put(out, number * 1000);
    put(out, points);
    put(out, static_cast<std::uint32_t>(blocks.size()));
    put(out, 0u);
    for (const Block& b : blocks) {
        put(out, b.type);
        put(out, static_cast<std::uint32_t>(b.body.size()));
        out.insert(out.end(), b.body.begin(), b.body.end());
    }
    out.resize((out.size() + FrameDecoder::Unit - 1) / FrameDecoder::Unit * FrameDecoder::Unit);
    set(out, 12, static_cast<std::uint32_t>(out.size()));
    return out;
}

inline Block points_block(const std::vector<Point>& points) {
    Block b{1, {}};
    for (const Point& p : points)
        for (const float v : {p.x, p.y, p.z, p.speed}) put(b.body, v);
    return b;
}

inline Block side_block(const std::vector<Point>& points) {
    Block b{7, {}};
    for (const Point& p : points) {
        const auto snr = static_cast<std::uint16_t>(static_cast<int>(p.snr_db.value_or(0) * 10 + 0.5f));
        put(b.body, std::uint32_t(snr) | std::uint32_t(400) << 16);  // noise 40.0 dB
    }
    return b;
}

// As the demo sends it: with no point, block 1 is there and empty, and block 7 is not.
inline Bytes frame(std::uint32_t number, const std::vector<Point>& points) {
    std::vector<Block> blocks{points_block(points)};
    if (!points.empty()) blocks.push_back(side_block(points));
    return frame(number, static_cast<std::uint32_t>(points.size()), blocks);
}

}  // namespace cabin_sensor::made_up
