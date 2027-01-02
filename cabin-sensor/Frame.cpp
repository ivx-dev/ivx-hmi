#include "Frame.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cabin_sensor {
namespace {

constexpr std::uint8_t Start[8] = {2, 1, 4, 3, 6, 5, 8, 7};
constexpr std::uint32_t PointsBlock = 1, SideBlock = 7;
constexpr std::size_t BlockHeader = 8, PointBytes = 16, SideBytes = 4;
constexpr std::uint32_t MaxBlocks = 32;

std::uint32_t u32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | std::uint32_t(p[1]) << 8 | std::uint32_t(p[2]) << 16 | std::uint32_t(p[3]) << 24;
}
std::int16_t i16(const std::uint8_t* p) { return static_cast<std::int16_t>(std::uint16_t(p[0] | p[1] << 8)); }
float f32(const std::uint8_t* p) {
    const std::uint32_t bits = u32(p);
    float f;
    std::memcpy(&f, &bits, sizeof f);
    return f;
}

// No radar of this kind sees further or faster: bytes that were shifted rarely pass. False for NaN.
bool possible(const Point& p) {
    return std::fabs(p.x) <= 300 && std::fabs(p.y) <= 300 && std::fabs(p.z) <= 300 && std::fabs(p.speed) <= 100;
}

}  // namespace

// The buffer begins with Start. What is wrong is said as soon as it can be seen, so that a length that lies does not hold
// up the frames after it; the verdict does not depend on how much more has arrived.
FrameDecoder::Verdict FrameDecoder::look(Frame& out, std::size_t& length) const {
    const std::uint8_t* const b = buffer_.data();
    const std::size_t have = buffer_.size();
    // The frame's own bytes contain no other start: a frame that was cut is followed by the next one's.
    const auto inner = std::search(buffer_.begin() + sizeof Start, buffer_.end(), std::begin(Start), std::end(Start));
    const auto next = static_cast<std::size_t>(inner - buffer_.begin());  // `have` if there is none
    if (have < HeaderBytes) return inner == buffer_.end() ? Verdict::More : Verdict::Broken;

    length = u32(b + 12);
    const std::uint32_t points = u32(b + 28), blocks = u32(b + 32);
    if (length < HeaderBytes || length > MaxFrame || length % Unit || blocks > MaxBlocks || points > MaxFrame / PointBytes)
        return Verdict::Broken;
    if (next < have && next + sizeof Start <= length) return Verdict::Broken;

    std::size_t at = HeaderBytes, points_at = 0, side_at = 0;
    for (std::uint32_t i = 0; i < blocks; ++i) {
        if (length - at < BlockHeader) return Verdict::Broken;
        if (have < at + BlockHeader) return Verdict::More;
        const std::uint32_t type = u32(b + at), size = u32(b + at + 4);
        at += BlockHeader;
        if (size > length - at) return Verdict::Broken;
        if (type == PointsBlock) {
            if (points_at || size != points * PointBytes) return Verdict::Broken;
            points_at = at;
        } else if (type == SideBlock) {
            if (side_at || size != points * SideBytes) return Verdict::Broken;
            side_at = at;
        }
        at += size;
    }
    if (length != (at + Unit - 1) / Unit * Unit) return Verdict::Broken;
    if (points && !points_at) return Verdict::Broken;
    if (have < length) return Verdict::More;
    // Cut by a few bytes: the next start reaches into its end. Up to three may as well be a noise value: the frame counts,
    // and they are left in the buffer for the next one, in case they are its first.
    std::size_t reach = 0;
    for (std::size_t n = 1; n < sizeof Start; ++n)
        if (std::equal(Start, Start + n, b + length - n)) reach = n;
    if (reach > 3) return Verdict::Broken;
    length -= reach;

    out.number = u32(b + 20);
    out.subframe = u32(b + 36);
    out.points.clear();
    out.points.reserve(points);
    for (std::uint32_t i = 0; i < points; ++i) {
        const std::uint8_t* const p = b + points_at + i * PointBytes;
        Point point{f32(p), f32(p + 4), f32(p + 8), f32(p + 12), std::nullopt};
        if (!possible(point)) return Verdict::Broken;
        if (side_at) point.snr_db = i16(b + side_at + i * SideBytes) * 0.1f;
        out.points.push_back(point);
    }
    return Verdict::Whole;
}

void FrameDecoder::drain(std::vector<Frame>& out) {
    for (;;) {
        const auto start = std::search(buffer_.begin(), buffer_.end(), std::begin(Start), std::end(Start));
        if (start == buffer_.end()) {  // perhaps the first bytes of a start
            if (buffer_.size() >= sizeof Start) buffer_.erase(buffer_.begin(), buffer_.end() - (sizeof Start - 1));
            return;
        }
        buffer_.erase(buffer_.begin(), start);
        Frame frame;
        std::size_t length = 0;
        switch (look(frame, length)) {
        case Verdict::More: return;
        case Verdict::Broken:
            ++broken_;
            buffer_.erase(buffer_.begin(), buffer_.begin() + sizeof Start);
            break;
        case Verdict::Whole:
            out.push_back(std::move(frame));
            buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(length));
            break;
        }
    }
}

std::vector<Frame> FrameDecoder::feed(const std::uint8_t* bytes, std::size_t size) {
    std::vector<Frame> out;
    while (size) {  // in parts, so that the buffer stays small whatever is handed in
        const std::size_t n = std::min<std::size_t>(size, 4096);
        buffer_.insert(buffer_.end(), bytes, bytes + n);
        bytes += n;
        size -= n;
        drain(out);
    }
    return out;
}

}  // namespace cabin_sensor
