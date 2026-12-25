#pragma once

// What a process may read of the vehicle, and when it counts (IVX-VEH §4.0; s-e069938d notes/vehicle-observer.md, "When a
// value is valid"). Plain C++: no gRPC, no clock of its own. Whose paths they are and what they mean says who makes the table.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ivx::vehicle {

// How the Databroker has it. Here each is a number: a whole one has a sign or none; a switch is 0 or 1; a word its place in the
// row's `words`; a list, of whatever type, how many it has, and `Reading::list` says which, in letters. Free text, as a colour,
// is a list of one.
enum class Kind { Float, Whole, Switch, Word, List };

struct Row {
    std::string_view path;
    Kind kind = Kind::Float;
    float low = 0, high = 1;  // outside: not a reading
    bool settable = false;    // may be asked for, with a token of its own
    std::vector<std::string_view> words{};  // of a Word; another is not a reading
    uint32_t age = 5000;      // ms that one publication counts
    bool stays = false;       // each unbroken stretch of it not being 0 has a number
    // An attribute of the car, as its brand: the Databroker tells it when a subscription begins and never again, for it drops
    // an equal value of whatever is not continuous. So what it holds counts, however old, for as long as we are connected.
    bool fixed = false;
};

struct Reading {
    float value;  // seven digits
    std::vector<std::string> list{};  // of a List
    uint64_t stay = 0;  // one unbroken stretch, where the row asks for it; never the same number again
    double exact = 0;  // `value` as it was published: for a place on the earth, or a number of 64 bits
    bool operator==(float other) const { return value == other; }
};

// The Databroker keeps a value when its provider is gone, and says nothing of that. So a number counts only when it was
// published again while we listened, and for as long as its row says.
class Readings {
public:
    explicit Readings(std::vector<Row> rows, uint64_t stays = 0) : rows_(std::move(rows)), held_(rows_.size()), stays_(stays) {}  // they count up from here
    const std::vector<Row>& rows() const { return rows_; }

    // A subscription begins or has ended: nothing is known. Its first message says what the Databroker holds, however
    // old, so nothing counts from it.
    void restart() { std::fill(held_.begin(), held_.end(), Held{}); }
    // One path of a message. `published` is the Databroker's own time of receipt: another one is another publication,
    // also when its clock was set back.
    void take(size_t row, std::optional<double> value, int64_t published, uint64_t now, std::vector<std::string> list = {}) {
        auto& r = held_[row];
        const auto& is = rows_[row];
        const bool fresh = r.seen && published != r.published;
        r.seen = true;
        r.published = published;
        if (value && !(*value >= is.low && *value <= is.high)) value.reset();
        if (!value) return r.value.reset();
        if (!fresh && !is.fixed) return;
        const auto before = at(row, now);
        const uint64_t stay = !is.stays || *value == 0 ? 0 : before && before->stay ? before->stay : ++stays_;
        r.value = Reading{float(*value), std::move(list), stay, *value};
        r.until = is.fixed ? UINT64_MAX : now + is.age;
    }
    std::optional<Reading> at(size_t row, uint64_t now) const {
        const auto& r = held_[row];
        return r.value && now < r.until ? r.value : std::nullopt;
    }

private:
    struct Held {
        bool seen = false;
        int64_t published = 0;
        std::optional<Reading> value;
        uint64_t until = 0;
    };
    std::vector<Row> rows_;
    std::vector<Held> held_;
    uint64_t stays_;
};

}  // namespace ivx::vehicle
