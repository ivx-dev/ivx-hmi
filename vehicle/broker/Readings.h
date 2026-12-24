#pragma once

// What the Vehicle Observer may read of the cabin, its air and who sits where, and when it counts (IVX-VEH §4.0; s-e069938d
// notes/vehicle-observer.md, "When a value is valid"). Plain C++: no gRPC, no clock of its own.

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace ivx::vehicle {

enum class Use { Measured, Set, Fan, Seat };

struct Row {
    std::string_view path;
    Use use;
    std::string_view zone;  // or the seat
    float low, high;  // outside: not a reading
    bool settable = false;  // may be asked for, with the gateway's own token (allowlist, `capabilities`)
};

// The rows for the cabin of s-e069938d models/vehicle/allowlist.yaml, revision 1. A row more is a wider read grant.
inline constexpr std::array<Row, 8> Rows{{
    {"Vehicle.Cabin.HVAC.AmbientAirTemperature", Use::Measured, "cabin", -60, 100},
    {"Vehicle.Cabin.HVAC.Station.Row1.Driver.Temperature", Use::Set, "driver", 0, 50, true},
    {"Vehicle.Cabin.HVAC.Station.Row1.Passenger.Temperature", Use::Set, "passenger", 0, 50, true},
    {"Vehicle.Cabin.HVAC.Station.Row2.Driver.Temperature", Use::Set, "rear", 0, 50},
    {"Vehicle.Cabin.HVAC.Station.Row1.Driver.FanSpeed", Use::Fan, "driver", 0, 100, true},
    {"Vehicle.Cabin.Seat.Row1.DriverSide.OccupancyStatus", Use::Seat, "driver_seat", 0, 1},  // 1: taken
    {"Vehicle.Cabin.Seat.Row1.PassengerSide.OccupancyStatus", Use::Seat, "front_seat", 0, 1},
    {"Vehicle.Cabin.Seat.Row2.DriverSide.OccupancyStatus", Use::Seat, "rear_seat", 0, 1},
}};

struct Reading {
    float value;
    uint64_t stay = 0;  // of a seat that is taken: one unbroken stretch of it, never the same number again
    bool operator==(float other) const { return value == other; }
};

// The Databroker keeps a value when its provider is gone, and says nothing of that. So a number counts only when it was
// published again while we listened, and for five seconds, a seat for three.
class Readings {
public:
    static constexpr uint64_t age(size_t row) { return Rows[row].use == Use::Seat ? 3000 : 5000; }  // ms
    explicit Readings(uint64_t stays = 0) : stays_(stays) {}  // they count up from here

    // A subscription begins or has ended: nothing is known. Its first message says what the Databroker holds, however
    // old, so nothing counts from it.
    void restart() { held_ = {}; }
    // One path of a message. `published` is the Databroker's own time of receipt: another one is another publication,
    // also when its clock was set back.
    void take(size_t row, std::optional<float> value, int64_t published, uint64_t now) {
        auto& r = held_[row];
        const bool fresh = r.seen && published != r.published;
        r.seen = true;
        r.published = published;
        if (value && !(*value >= Rows[row].low && *value <= Rows[row].high)) value.reset();
        if (!value) return r.value.reset();
        if (!fresh) return;
        const auto before = at(row, now);
        const uint64_t stay = Rows[row].use != Use::Seat || *value != 1 ? 0 : before && before->stay ? before->stay : ++stays_;
        r.value = Reading{*value, stay};
        r.until = now + age(row);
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
    std::array<Held, Rows.size()> held_{};
    uint64_t stays_;
};

}  // namespace ivx::vehicle
