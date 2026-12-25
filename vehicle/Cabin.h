#pragma once

// What the Vehicle Observer reads of the cabin: its air, and who sits where.

#include "Readings.h"

#include <string_view>
#include <vector>

namespace ivx::vehicle {

enum class Use { Measured, Set, Fan, Seat };

struct Place {
    Row row;
    Use use;
    std::string_view zone;  // or the seat
};

// The rows for the cabin of s-e069938d models/vehicle/allowlist.yaml, revision 1. A row more is a wider read grant.
inline const std::vector<Place>& cabin() {
    static const std::vector<std::string_view> Sits{"EMPTY", "OCCUPIED"};
    static const std::vector<Place> places{
        {{"Vehicle.Cabin.HVAC.AmbientAirTemperature", Kind::Float, -60, 100}, Use::Measured, "cabin"},
        {{"Vehicle.Cabin.HVAC.Station.Row1.Driver.Temperature", Kind::Float, 0, 50, true}, Use::Set, "driver"},
        {{"Vehicle.Cabin.HVAC.Station.Row1.Passenger.Temperature", Kind::Float, 0, 50, true}, Use::Set, "passenger"},
        {{"Vehicle.Cabin.HVAC.Station.Row2.Driver.Temperature", Kind::Float, 0, 50}, Use::Set, "rear"},
        {{"Vehicle.Cabin.HVAC.Station.Row1.Driver.FanSpeed", Kind::Whole, 0, 100, true}, Use::Fan, "driver"},
        {{"Vehicle.Cabin.Seat.Row1.DriverSide.OccupancyStatus", Kind::Word, 0, 1, false, Sits, 3000, true}, Use::Seat, "driver_seat"},
        {{"Vehicle.Cabin.Seat.Row1.PassengerSide.OccupancyStatus", Kind::Word, 0, 1, false, Sits, 3000, true}, Use::Seat, "front_seat"},
        {{"Vehicle.Cabin.Seat.Row2.DriverSide.OccupancyStatus", Kind::Word, 0, 1, false, Sits, 3000, true}, Use::Seat, "rear_seat"},
    };
    return places;
}
inline std::vector<Row> cabinRows() {
    std::vector<Row> rows;
    for (const auto& place : cabin()) rows.push_back(place.row);
    return rows;
}

}  // namespace ivx::vehicle
