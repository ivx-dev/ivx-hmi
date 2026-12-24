#pragma once

// What the Vehicle Observer may read of the cabin's air, and when a number counts (IVX-VEH §4.0; s-e069938d
// notes/vehicle-observer.md, "When a value is valid"). Plain C++: no gRPC, no clock of its own.

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace ivx::vehicle {

enum class Use { Measured, Set, Fan };

struct Row {
    std::string_view path;
    Use use;
    std::string_view zone;
    float low, high;  // outside: not a reading
};

// The rows for the air of s-e069938d models/vehicle/allowlist.yaml, revision 1. A row more is a wider read grant.
inline constexpr std::array<Row, 5> Rows{{
    {"Vehicle.Cabin.HVAC.AmbientAirTemperature", Use::Measured, "cabin", -60, 100},
    {"Vehicle.Cabin.HVAC.Station.Row1.Driver.Temperature", Use::Set, "driver", 0, 50},
    {"Vehicle.Cabin.HVAC.Station.Row1.Passenger.Temperature", Use::Set, "passenger", 0, 50},
    {"Vehicle.Cabin.HVAC.Station.Row2.Driver.Temperature", Use::Set, "rear", 0, 50},
    {"Vehicle.Cabin.HVAC.Station.Row1.Driver.FanSpeed", Use::Fan, "driver", 0, 100},
}};

// The Databroker keeps a value when its provider is gone, and says nothing of that. So a number counts only when it was
// published again while we listened, and for five seconds.
class Readings {
public:
    static constexpr uint64_t Age = 5000;  // ms

    // A subscription begins or has ended: nothing is known. Its first message says what the Databroker holds, however
    // old, so nothing counts from it.
    void restart() { *this = {}; }
    // One path of a message. `published` is the Databroker's own time of receipt: another one is another publication,
    // also when its clock was set back.
    void take(size_t row, std::optional<float> value, int64_t published, uint64_t now) {
        auto& r = held_[row];
        const bool fresh = r.seen && published != r.published;
        r.seen = true;
        r.published = published;
        if (value && !(*value >= Rows[row].low && *value <= Rows[row].high)) value.reset();
        if (!value) r.value.reset();
        else if (fresh) r.value = value, r.until = now + Age;
    }
    std::optional<float> at(size_t row, uint64_t now) const {
        const auto& r = held_[row];
        return r.value && now < r.until ? r.value : std::nullopt;
    }

private:
    struct Held {
        bool seen = false;
        int64_t published = 0;
        std::optional<float> value;
        uint64_t until = 0;
    };
    std::array<Held, Rows.size()> held_{};
};

}  // namespace ivx::vehicle
