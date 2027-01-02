#pragma once
// The lines between a dial and the unit (../../PROTOCOL.md), for both ends: the dial's firmware and dials/usb read and write
// them by this file. No board's header belongs here: it is tested on a PC.
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace ivx::dial {

constexpr uint32_t Protocol = 1;
constexpr size_t MaxLine = 80;    // without its end
constexpr size_t MaxTitle = 48;   // bytes
constexpr int32_t Late = 300;     // ms: a move older than this is for nothing
constexpr int32_t Beat = 1000;    // ms from one beat of the unit to the next
constexpr int32_t Silent = 3000;  // ms without a line: the other end is not there

enum class Kind { Back, Pressed, Forward };
enum class Side { None, Left, Right };

// In hundredths, so that 21.5 is exact.
struct Value {
    int32_t at = 0, min = 0, max = 0;
    bool operator==(const Value& o) const { return at == o.at && min == o.min && max == o.max; }
};

// Bytes to lines. A line that is too long is dropped whole.
class Lines {
public:
    template <class Line>
    void take(char c, Line&& line) {
        if (c != '\n') {
            if (line_.size() == MaxLine) long_ = true;
            else line_ += c;
            return;
        }
        if (!line_.empty() && line_.back() == '\r') line_.pop_back();
        const bool whole = !long_;
        long_ = false;
        std::string one;
        one.swap(line_);
        if (whole) line(std::string_view(one));
    }

private:
    std::string line_;
    bool long_ = false;
};

namespace detail {

// The words of a line, one space between two; false: too many, or an empty one.
template <size_t N>
bool words(std::string_view line, std::string_view (&to)[N], size_t& count) {
    for (count = 0;;) {
        const auto space = line.find(' ');
        if (count == N || line.substr(0, space).empty()) return false;
        to[count++] = line.substr(0, space);
        if (space == line.npos) return true;
        line.remove_prefix(space + 1);
    }
}

inline std::optional<uint32_t> number(std::string_view s) {
    uint32_t n = 0;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), n);
    if (s.empty() || r.ec != std::errc() || r.ptr != s.data() + s.size()) return {};
    return n;
}

inline bool word(std::string_view s, size_t most, std::string_view also) {
    if (s.empty() || s.size() > most) return false;
    for (const char c : s)
        if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && also.find(c) == also.npos) return false;
    return true;
}

// How many bytes the character at the start of s has; 0: none that may be shown.
inline size_t character(std::string_view s) {
    if (s.empty()) return 0;
    const auto c = static_cast<unsigned char>(s[0]);
    if (c < 0x80) return c >= 0x20 && c != 0x7f;
    const size_t n = c >= 0xc2 && c < 0xe0 ? 2 : c >= 0xe0 && c < 0xf0 ? 3 : c >= 0xf0 && c < 0xf5 ? 4 : 0;
    if (s.size() < n) return 0;
    for (size_t i = 1; i < n; ++i)
        if ((static_cast<unsigned char>(s[i]) & 0xc0) != 0x80) return 0;
    return n;
}

// [-]digits[.d[d]], at most six digits before the point.
inline std::optional<int32_t> hundredths(std::string_view s) {
    const bool minus = !s.empty() && s[0] == '-';
    if (minus) s.remove_prefix(1);
    const auto point = s.find('.');
    const auto whole = s.substr(0, point);
    const auto n = number(whole);
    if (!n || whole.size() > 6) return {};
    int32_t v = int32_t(*n) * 100;
    if (point != s.npos) {
        const auto part = s.substr(point + 1);
        const auto p = number(part);
        if (!p || part.size() > 2) return {};
        v += int32_t(*p) * (part.size() == 1 ? 10 : 1);
    }
    return minus ? -v : v;
}

}  // namespace detail

inline bool isName(std::string_view s) { return detail::word(s, 32, "-"); }
inline bool isVersion(std::string_view s) { return detail::word(s, 16, ".-"); }
inline bool isValue(const Value& v) {
    constexpr int32_t most = 99999999;
    return v.min < v.max && v.min <= v.at && v.at <= v.max && v.min >= -most && v.max <= most;
}

// A number as a person reads it: 21, 21.5, -0.25.
inline std::string text(int32_t hundredths) {
    const uint32_t n = hundredths < 0 ? 0u - uint32_t(hundredths) : uint32_t(hundredths);
    std::string s = (hundredths < 0 ? "-" : "") + std::to_string(n / 100);
    if (n % 100) s += '.', s += char('0' + n % 100 / 10);
    if (n % 10) s += char('0' + n % 10);
    return s;
}

// What of a text may be a title: cut between two characters, without what is none.
inline std::string asTitle(std::string_view s) {
    std::string title;
    while (!s.empty()) {
        const size_t n = detail::character(s);
        if (title.size() + n > MaxTitle) break;
        title += s.substr(0, n);
        s.remove_prefix(n ? n : 1);
    }
    return title;
}

// ---- from the dial

struct FromDial {
    enum What { Hello, Beat, Move } what;
    uint32_t protocol = 0, n = 0, ms = 0;  // ms: the dial's clock
    std::string version = {}, name = {};
    Kind kind = Kind::Back;
};

inline std::optional<FromDial> fromDial(std::string_view line) {
    std::string_view w[4];
    size_t n;
    if (!detail::words(line, w, n)) return {};
    if (w[0] == "hello" && n == 4) {
        const auto protocol = detail::number(w[1]);
        if (!protocol || !isVersion(w[2]) || !isName(w[3])) return {};
        FromDial m{FromDial::Hello};
        m.protocol = *protocol, m.version = w[2], m.name = w[3];
        return m;
    }
    if (w[0] == "beat" && n == 3) {
        const auto which = detail::number(w[1]), ms = detail::number(w[2]);
        if (!which || !ms) return {};
        FromDial m{FromDial::Beat};
        m.n = *which, m.ms = *ms;
        return m;
    }
    const bool back = w[0] == "back", press = w[0] == "press";
    if (n != 2 || (!back && !press && w[0] != "forward")) return {};
    const auto ms = detail::number(w[1]);
    if (!ms) return {};
    FromDial m{FromDial::Move};
    m.kind = back ? Kind::Back : press ? Kind::Pressed : Kind::Forward, m.ms = *ms;
    return m;
}

inline std::string helloLine(std::string_view version, std::string_view name) {
    return "hello " + std::to_string(Protocol) + ' ' + std::string(version) + ' ' + std::string(name) + '\n';
}
inline std::string beatLine(uint32_t n, uint32_t ms) { return "beat " + std::to_string(n) + ' ' + std::to_string(ms) + '\n'; }
inline std::string moveLine(Kind kind, uint32_t ms) {
    return (kind == Kind::Back ? "back " : kind == Kind::Pressed ? "press " : "forward ") + std::to_string(ms) + '\n';
}

// ---- from the unit

struct FromUnit {
    enum What { Hello, Beat, Side, Title, Words, Value, Turns, Look, Asleep } what;
    uint32_t n = 0;
    dial::Side side = dial::Side::None;
    std::string title = {};            // or the words
    std::optional<dial::Value> value = {};  // none: there is none to show
    bool yes = false;                  // it turns; by day; asleep
};

inline std::optional<FromUnit> fromUnit(std::string_view line) {
    if (line == "title" || line.substr(0, 6) == "title ") {
        FromUnit m{FromUnit::Title};
        m.title = line.substr(line.size() < 6 ? line.size() : 6);
        if (asTitle(m.title) != m.title) return {};
        return m;
    }
    if (line == "words" || line.substr(0, 6) == "words ") {
        FromUnit m{FromUnit::Words};
        m.title = line.substr(line.size() < 6 ? line.size() : 6);
        if (asTitle(m.title) != m.title) return {};
        return m;
    }
    std::string_view w[4];
    size_t n;
    if (!detail::words(line, w, n)) return {};
    if (w[0] == "hello" && n == 1) return FromUnit{FromUnit::Hello};
    if (w[0] == "beat" && n == 2) {
        const auto which = detail::number(w[1]);
        if (!which) return {};
        FromUnit m{FromUnit::Beat};
        m.n = *which;
        return m;
    }
    if (w[0] == "side" && n == 2 && (w[1] == "left" || w[1] == "right" || w[1] == "none")) {
        FromUnit m{FromUnit::Side};
        m.side = w[1] == "left" ? Side::Left : w[1] == "right" ? Side::Right : Side::None;
        return m;
    }
    if (w[0] == "value" && n == 1) return FromUnit{FromUnit::Value};
    if (w[0] == "value" && n == 4) {
        const auto at = detail::hundredths(w[1]), min = detail::hundredths(w[2]), max = detail::hundredths(w[3]);
        if (!at || !min || !max) return {};
        FromUnit m{FromUnit::Value};
        m.value = dial::Value{*at, *min, *max};
        if (!isValue(*m.value)) return {};
        return m;
    }
    if (w[0] == "turns" && n == 2 && (w[1] == "yes" || w[1] == "no")) {
        FromUnit m{FromUnit::Turns};
        m.yes = w[1] == "yes";
        return m;
    }
    if (w[0] == "look" && n == 2 && (w[1] == "day" || w[1] == "night")) {
        FromUnit m{FromUnit::Look};
        m.yes = w[1] == "day";
        return m;
    }
    if (w[0] == "asleep" && n == 2 && (w[1] == "yes" || w[1] == "no")) {
        FromUnit m{FromUnit::Asleep};
        m.yes = w[1] == "yes";
        return m;
    }
    return {};
}

inline std::string beatLine(uint32_t n) { return "beat " + std::to_string(n) + '\n'; }
inline std::string sideLine(Side s) { return s == Side::Left ? "side left\n" : s == Side::Right ? "side right\n" : "side none\n"; }
inline std::string titleLine(std::string_view s) {
    const auto title = asTitle(s);
    return title.empty() ? "title\n" : "title " + title + '\n';
}
inline std::string wordsLine(std::string_view s) {
    const auto words = asTitle(s);
    return words.empty() ? "words\n" : "words " + words + '\n';
}
inline std::string turnsLine(bool yes) { return yes ? "turns yes\n" : "turns no\n"; }
inline std::string valueLine(const std::optional<Value>& v) {
    return v && isValue(*v) ? "value " + text(v->at) + ' ' + text(v->min) + ' ' + text(v->max) + '\n' : "value\n";
}
inline std::string lookLine(bool day) { return day ? "look day\n" : "look night\n"; }
inline std::string asleepLine(bool yes) { return yes ? "asleep yes\n" : "asleep no\n"; }

}  // namespace ivx::dial
