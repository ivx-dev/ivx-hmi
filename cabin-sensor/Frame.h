// The frames that TI's out-of-box demo (mmWave SDK 3.x, xWR18xx) writes to its data port, little-endian throughout:
//
//   offset  0  8 bytes    02 01 04 03 06 05 08 07
//           8  8 x u32    version, length of the whole frame, platform, frame number, CPU cycles, points, blocks, subframe
//          40  blocks     u32 type, u32 length of what follows, then that
//           .  padding    up to a multiple of 32, counted in the length
//
//   block 1   per point: f32 x, y, z (metres; x to the sensor's right, y away from it, z up), f32 speed (m/s, + is away)
//   block 7   per point: i16 signal over noise, i16 noise (0.1 dB)
//
// Any other block is skipped. A frame in which anything contradicts anything else is dropped whole.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace cabin_sensor {

struct Point {
    float x = 0, y = 0, z = 0;
    float speed = 0;
    std::optional<float> snr_db;  // none: the demo was told not to send block 7
};

struct Frame {
    std::uint32_t number = 0;
    std::uint32_t subframe = 0;
    std::vector<Point> points;
};

class FrameDecoder {
public:
    static constexpr std::size_t HeaderBytes = 40;
    static constexpr std::size_t Unit = 32;
    static constexpr std::size_t MaxFrame = 32 * 1024;  // config/*.cfg makes a few KB at most

    // The next bytes of the port, however they were cut. The whole frames that they complete.
    std::vector<Frame> feed(const std::uint8_t* bytes, std::size_t size);

    // The port was opened anew: what was begun will not be finished.
    void reset() { buffer_.clear(); }

    std::uint64_t broken() const { return broken_; }   // begun and dropped
    std::size_t waiting() const { return buffer_.size(); }

private:
    enum class Verdict { Whole, More, Broken };
    Verdict look(Frame& out, std::size_t& length) const;
    void drain(std::vector<Frame>& out);

    std::vector<std::uint8_t> buffer_;
    std::uint64_t broken_ = 0;
};

}  // namespace cabin_sensor
