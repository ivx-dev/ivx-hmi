#include "lib/HvacPlugin.hh"

#include "TimerService.hh"
#include "model.h"

#include <cmath>
#include <iterator>
#include <string_view>

namespace system_hvac {
namespace {

namespace rt = ::theia::runtime;

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }

float tenth(float celsius) { return std::round(celsius * 10) / 10; }  // the last digit of a sensor is no change

// The air, of the Vehicle Observer, or nothing: what it said before is not true any more when it does not answer.
HvacState read(HvacPluginState& s) {
    HvacState m{};
    if (!s.vehicle) {
        auto vehicle = std::make_unique<netgraph::VehicleObserverRef>();
        if (!vehicle->connect(100)) return m;
        s.vehicle = std::move(vehicle);
    }
    const auto r = rt::call<CabinAir>(*s.vehicle, CabinAirGet{}, 0, 300);
    if (r.tag != rt::CallTag::Reply) {
        s.vehicle.reset();
        return m;
    }
    m.stand_in = r.reply.source == system_vehicle_observer_CarAreaSource_CarAreaSource_CAR_AREA_STAND_IN;
    for (size_t i = 0; i < r.reply.zone_count && m.zones_count < std::size(m.zones); ++i) {
        const auto& from = r.reply.zone[i];
        auto& to = m.zones[m.zones_count++];
        put(to.name, from.zone);
        if (from.celsius_count) to.celsius[to.celsius_count++] = tenth(from.celsius[0]);
        if (from.set_celsius_count) to.set_celsius[to.set_celsius_count++] = tenth(from.set_celsius[0]);
        if (from.fan_percent_count) to.fan_percent[to.fan_percent_count++] = from.fan_percent[0];
    }
    return m;
}

// Two states that say the same are one: the view and Nina are told of a change only.
std::string words(const HvacState& m) {
    std::string out = m.stand_in ? "stand-in" : "";
    for (size_t i = 0; i < m.zones_count; ++i) {
        const auto& z = m.zones[i];
        out += std::string("|") + z.name + ' ' + (z.celsius_count ? std::to_string(z.celsius[0]) : "-") + ' ' +
               (z.set_celsius_count ? std::to_string(z.set_celsius[0]) : "-") + ' ' + (z.fan_percent_count ? std::to_string(z.fan_percent[0]) : "-");
    }
    return out;
}

void look(HvacPlugin& node, HvacPluginState& s) {
    auto m = read(s);
    auto said = words(m);
    if (said == s.told) return;
    s.told = std::move(said);
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.now.stamp.revision + 1;
    s.now = m;
    node.broadcast_events_hvac_state(m);
    if (s.nina) s.nina->changed(m.stamp.revision);
}

}  // namespace

void HvacPlugin::init(HvacPluginState& s) {
    s.start = ivx::plugin::newStart();
    s.now.has_stamp = true;
    put(s.now.stamp.start, s.start);
    s.now.stamp.revision = 1;
    pg_watch<HvacState>([this] { rt::post_info(*this, "listeners"); });
    const ivx::plugin::Identity me{tipc_instance(), "hvac", s.start, "0.1.0", ivx::plugin::Model};
    s.core = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, me);
    s.nina = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Nina, me);
    rt::post_info(*this, "tick");
}

void HvacPlugin::handle_info(const char* info, HvacPluginState& s) {
    const std::string_view what = info;
    if (what == "tick") {
        look(*this, s);
        rt::process_timers().send_after(1000, *this, "tick");
    } else if (what == "listeners") {
        broadcast_events_hvac_state(s.now);
    }
}

HvacState HvacPlugin::handle_call(const HvacNow&, HvacPluginState& s) { return s.now; }

}  // namespace system_hvac
