#pragma once
// The dial's colours and its arc. The colours are roles of the System UI's (system-ui/qml/Theme.qml, where Solarized's licence
// is), the same values: firmware_test compares them. No board's header belongs here.
#include "Protocol.h"

namespace ivx::dial {

struct Palette {
    uint32_t background, surface, text, muted, accent;
};
constexpr Palette Night{0x002b36, 0x073642, 0x93a1a1, 0x839496, 0xcb4b16};
constexpr Palette Day{0xfdf6e3, 0xeee8d5, 0x073642, 0x586e75, 0xcb4b16};

// The arc is open at the bottom: 270 degrees, clockwise from the lower left. 0 is at three o'clock, as the display's library counts.
constexpr int ArcFrom = 135, ArcWhole = 270;
inline int arc(const Value& v) { return isValue(v) ? int(int64_t(v.at - v.min) * ArcWhole / (int64_t(v.max) - v.min)) : 0; }

// The display's font has ASCII only: every other character is one question mark.
inline std::string ascii(std::string_view s) {
    std::string out;
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x80) out += c;
        else if (u >= 0xc0) out += '?';
    }
    return out;
}

}  // namespace ivx::dial
