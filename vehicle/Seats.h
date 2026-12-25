#pragma once

// What the Vehicle Observer reads of the vehicle's Databroker: who sits where.

#include "Readings.h"

#include <string_view>
#include <vector>

namespace ivx::vehicle {

struct Seat {
    std::string_view path, name;
};

// The rows for the seats of s-e069938d models/vehicle/allowlist.yaml, revision 1. A row more is a wider read grant.
inline const std::vector<Seat>& seats() {
    static const std::vector<Seat> all{
        {"Vehicle.Cabin.Seat.Row1.DriverSide.OccupancyStatus", "driver_seat"},
        {"Vehicle.Cabin.Seat.Row1.PassengerSide.OccupancyStatus", "front_seat"},
        {"Vehicle.Cabin.Seat.Row2.DriverSide.OccupancyStatus", "rear_seat"},
    };
    return all;
}
inline std::vector<Row> seatRows() {
    std::vector<Row> rows;
    for (const auto& seat : seats()) rows.push_back({seat.path, Kind::Word, 0, 1, false, {"EMPTY", "OCCUPIED"}, 3000, true});
    return rows;
}

}  // namespace ivx::vehicle
