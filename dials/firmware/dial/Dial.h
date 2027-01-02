#pragma once
// The dial's end of the line: what it has been told to show, and what it has to say. No board's header belongs here: the tests
// of dials/usb run this very class at the other end of a pty.
#include "Hand.h"
#include "Protocol.h"

#include <utility>

namespace ivx::dial {

struct Face {
    Side side = Side::None;
    std::string title;
    std::optional<Value> value;
    bool day = false, asleep = false;
    std::string words = {};  // the value as a person reads it; empty: its number, if there is one
    bool turns = true;       // a turn does something now
    bool operator==(const Face& o) const {
        return side == o.side && title == o.title && value == o.value && day == o.day && asleep == o.asleep && words == o.words && turns == o.turns;
    }
};

class Dial {
public:
    Dial(std::string version, std::string name) : version_(std::move(version)), name_(std::move(name)) {}

    void hear(char c, uint32_t ms) {
        lines_.take(c, [&](std::string_view line) {
            auto m = fromUnit(line);
            if (!m) return;
            heard_ = ms, ever_ = true;
            switch (m->what) {
            case FromUnit::Hello: hello_ = true; break;
            case FromUnit::Beat: beat_ = m->n; break;
            case FromUnit::Side: face_.side = m->side; break;
            case FromUnit::Title: face_.title = std::move(m->title); break;
            case FromUnit::Words: face_.words = std::move(m->title); break;
            case FromUnit::Turns: face_.turns = m->yes; break;
            case FromUnit::Value: face_.value = m->value; break;
            case FromUnit::Look: face_.day = m->yes; break;
            case FromUnit::Asleep: face_.asleep = m->yes; break;
            }
        });
    }

    void moved(Kind kind, uint32_t ms) { moves_.put(kind, ms); }

    // The next line with its end, or nothing. Asked for only when the line has room for the longest (MaxLine + 1): what
    // has been handed out is gone. A beat is given the time at which it goes out.
    std::string say(uint32_t now) {
        if (std::exchange(hello_, false)) return helloLine(version_, name_);
        if (const auto n = std::exchange(beat_, std::nullopt)) return beatLine(*n, now);
        if (const auto m = moves_.take(now)) return moveLine(m->kind, m->ms);
        return {};
    }

    // Once false it stays so until the next line: call it more often than the clock goes round (49 days).
    bool linked(uint32_t now) {
        if (ever_ && now - heard_ > uint32_t(Silent)) ever_ = false;
        return ever_;
    }
    const Face& face() const { return face_; }

private:
    const std::string version_, name_;
    Lines lines_;
    Moves moves_;
    Face face_;
    bool hello_ = true;  // said once without being asked: the dial has just started
    std::optional<uint32_t> beat_;
    uint32_t heard_ = 0;
    bool ever_ = false;
};

}  // namespace ivx::dial
