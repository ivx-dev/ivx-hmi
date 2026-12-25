#pragma once

// The signals of the vehicle's climate that this plugin reads and sets, and nobody else sets (ivx manifests/addresses.yaml,
// `vehicle`; a settable row more is entered there first). Its tokens have these paths and no more.

#include "Readings.h"

#include <string_view>
#include <vector>

namespace system_hvac {

enum class Use { Measured, Set, Fan };

struct Signal {
    ivx::vehicle::Row row;
    Use use;
    std::string_view zone;
};

inline const std::vector<Signal>& signals() {
    using ivx::vehicle::Kind;
    static const std::vector<Signal> all{
        {{"Vehicle.Cabin.HVAC.AmbientAirTemperature", Kind::Float, -60, 100}, Use::Measured, "cabin"},
        {{"Vehicle.Cabin.HVAC.Station.Row1.Driver.Temperature", Kind::Float, 0, 50, true}, Use::Set, "driver"},
        {{"Vehicle.Cabin.HVAC.Station.Row1.Passenger.Temperature", Kind::Float, 0, 50, true}, Use::Set, "passenger"},
        {{"Vehicle.Cabin.HVAC.Station.Row2.Driver.Temperature", Kind::Float, 0, 50}, Use::Set, "rear"},
        {{"Vehicle.Cabin.HVAC.Station.Row1.Driver.FanSpeed", Kind::Whole, 0, 100, true}, Use::Fan, "driver"},
    };
    return all;
}
inline std::vector<ivx::vehicle::Row> rows() {
    std::vector<ivx::vehicle::Row> out;
    for (const auto& one : signals()) out.push_back(one.row);
    return out;
}

}  // namespace system_hvac
