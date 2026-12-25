#include "lib/HvacPlugin.hh"

#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"
#include "model.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <string_view>

namespace system_hvac {
namespace {

namespace rt = ::theia::runtime;
using namespace system_ivx_plugin;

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
    m.stand_in = r.reply.source != system_vehicle_observer_CarAreaSource_CarAreaSource_CAR_AREA_VEHICLE;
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

constexpr auto Seen = std::chrono::seconds(3);  // for the vehicle to report what was asked for: her within_ms is above it
enum class What { Set, Fan };
constexpr std::string_view Settings[] = {" set", " fan"};

std::optional<float> reported(const system_hvac_HvacZone& z, What what) {
    if (what == What::Fan) return z.fan_percent_count ? std::optional(float(z.fan_percent[0])) : std::nullopt;
    return z.set_celsius_count ? std::optional(z.set_celsius[0]) : std::nullopt;
}
bool same(float a, float b) { return std::abs(a - b) < 0.05f; }

constexpr float Least[] = {16, 0}, Most[] = {28, 100}, Step = 1;

netgraph::CapabilityGatewayRef* gateway(HvacPluginState& s) {
    if (!s.gateway) {
        auto gateway = std::make_unique<netgraph::CapabilityGatewayRef>();
        if (!gateway->connect(100)) return nullptr;
        s.gateway = std::move(gateway);
    }
    return s.gateway.get();
}

// How far each setting can be moved: the gateway says what may be set at all, the vehicle where it is.
void reach(HvacPluginState& s, HvacState& now) {
    const auto to = now.zones_count ? gateway(s) : nullptr;
    if (!to) return;
    const auto r = rt::call<CabinAirCans>(*to, CabinAirCansGet{}, 0, 300);
    if (r.tag != rt::CallTag::Reply) return s.gateway.reset();
    for (size_t i = 0; i < now.zones_count; ++i) {
        auto& z = now.zones[i];
        const auto can = std::find_if(r.reply.zone, r.reply.zone + r.reply.zone_count, [&](const auto& one) { return std::string_view(one.zone) == z.name; });
        const bool any = can != r.reply.zone + r.reply.zone_count;
        for (const auto what : {What::Set, What::Fan}) {
            const auto is = reported(z, what);
            (what == What::Fan ? z.fan_reach : z.set_reach) =
                !any || !(what == What::Fan ? can->fan : can->celsius) ? HVAC_FIXED
                : !is ? HVAC_REACH_UNKNOWN : *is <= Least[int(what)] ? HVAC_LOWEST : *is >= Most[int(what)] ? HVAC_HIGHEST : HVAC_BETWEEN;
        }
    }
}

// What became of the requests, by what the vehicle reports now and did before.
void settle(HvacPluginState& s, HvacState& now) {
    const auto time = std::chrono::steady_clock::now();
    for (size_t i = 0; i < now.zones_count; ++i) {
        auto& z = now.zones[i];
        for (const auto what : {What::Set, What::Fan}) {
            const auto is = reported(z, what);
            const auto one = s.requests.find(z.name + std::string(Settings[int(what)]));
            if (one == s.requests.end()) continue;
            auto& r = one->second;
            const bool open = r.phase == HVAC_ASKED;
            if (is && open && !r.taken) {  // not handed on yet: nothing of it can be seen
            } else if (is && (open || r.phase == HVAC_NOT_SEEN) && same(*is, r.wanted)) r.phase = HVAC_CONFIRMED;
            else if (is && open && std::none_of(r.earlier.begin(), r.earlier.end(), [&](float v) { return same(v, *is); })) r.phase = HVAC_OVERTAKEN;
            else if (is && r.phase == HVAC_CONFIRMED && !same(*is, r.wanted)) r.phase = HVAC_OVERTAKEN;
        }
    }
    for (auto& [name, r] : s.requests)  // also of a zone that is not told any more
        if (r.phase == HVAC_ASKED && time >= r.until) r.phase = HVAC_NOT_SEEN;
    for (size_t i = 0; i < now.zones_count; ++i) {
        auto& z = now.zones[i];
        for (const auto what : {What::Set, What::Fan}) {
            const auto one = s.requests.find(z.name + std::string(Settings[int(what)]));
            if (one != s.requests.end()) (what == What::Fan ? z.fan_phase : z.set_phase) = one->second.phase;
        }
    }
}

// Two states that say the same are one: the view and Nina are told of a change only.
std::string words(const HvacState& m) {
    std::string out = m.stand_in ? "stand-in" : "";
    for (size_t i = 0; i < m.zones_count; ++i) {
        const auto& z = m.zones[i];
        out += std::string("|") + z.name + ' ' + (z.celsius_count ? std::to_string(z.celsius[0]) : "-") + ' ' +
               (z.set_celsius_count ? std::to_string(z.set_celsius[0]) : "-") + ' ' + (z.fan_percent_count ? std::to_string(z.fan_percent[0]) : "-") + ' ' +
               std::to_string(z.set_reach) + std::to_string(z.set_phase) + std::to_string(z.fan_reach) + std::to_string(z.fan_phase);
    }
    return out;
}

void tell(HvacPlugin& node, HvacPluginState& s, HvacState m) {
    settle(s, m);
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

void look(HvacPlugin& node, HvacPluginState& s) {
    auto m = read(s);
    reach(s, m);
    tell(node, s, m);
}

HvacAnswer answer(PluginReason reason, const HvacPluginState& s) {
    HvacAnswer m{};
    m.reason = reason;
    m.has_state = true;
    m.state = s.now;
    return m;
}

// It is asked before this is answered, so nobody reads the end of the one before it as its own. The vehicle is asked next.
// `wanted` is told what is set now, or will be when all goes well.
template <class Wanted> HvacAnswer ask(HvacPlugin& node, HvacPluginState& s, const char* zone, What what, Wanted wantedOf) {
    const auto zones = s.now.zones, end = zones + s.now.zones_count;
    const auto z = std::find_if(zones, end, [&](const auto& one) { return std::string_view(one.name) == zone; });
    if (z == end) return answer(PLUGIN_NO_SUCH, s);
    // What the car keeps itself, and what it says nothing of, is not asked for: the gateway is not troubled with it.
    if (const auto can = what == What::Fan ? z->fan_reach : z->set_reach; can == HVAC_FIXED || can == HVAC_REACH_UNKNOWN) return answer(PLUGIN_REFUSED, s);
    const auto name = zone + std::string(Settings[int(what)]);
    const auto before = s.requests.find(name);
    const std::optional<float> wanted = wantedOf(before != s.requests.end() && before->second.phase == HVAC_ASKED ? std::optional(before->second.wanted) : reported(*z, what));
    if (!wanted || !(*wanted >= Least[int(what)] && *wanted <= Most[int(what)])) return answer(PLUGIN_INVALID, s);
    auto& r = s.requests[name];
    // What the vehicle may still report before ours, and is nobody's hand: what is set now, and what was asked just before.
    if (r.phase != HVAC_ASKED && r.phase != HVAC_NOT_SEEN) r.earlier.clear();
    else r.earlier.push_back(r.wanted);
    if (const auto is = reported(*z, what)) r.earlier.push_back(*is);
    r.number = ++s.number;
    r.wanted = *wanted;
    r.taken = false;
    r.phase = HVAC_ASKED;
    r.until = std::chrono::steady_clock::now() + Seen;
    rt::post_info(node, ("send " + std::to_string(r.number) + " " + name).c_str());
    tell(node, s, s.now);
    return answer(PLUGIN_OK, s);
}

void send(HvacPluginState& s, uint32_t number, const std::string& name) {
    auto& r = s.requests[name];
    if (r.number != number) return;  // another was asked for since: only that one is sent
    const auto to = gateway(s);
    if (!to) return void(r.phase = HVAC_REFUSED);
    CabinAirSet m{};
    const auto space = name.rfind(' ');
    put(m.zone, name.substr(0, space));
    if (name.substr(space) == Settings[int(What::Fan)]) m.fan_percent[m.fan_percent_count++] = uint32_t(r.wanted);
    else m.set_celsius[m.set_celsius_count++] = r.wanted;
    const auto answer = rt::call<CabinAirAnswer>(*to, m, 0, 700);
    if (answer.tag != rt::CallTag::Reply) s.gateway.reset();  // it may have been handed on: only the vehicle can say
    else if (answer.reply.taken != system_vehicle_observer_CabinAirTaken_CabinAirTaken_CABIN_AIR_TAKEN &&
             answer.reply.taken != system_vehicle_observer_CabinAirTaken_CabinAirTaken_CABIN_AIR_TAKEN_UNKNOWN) return void(r.phase = HVAC_REFUSED);
    r.taken = true;
}

// While something is open the vehicle is asked more often.
void soon(HvacPlugin& node, HvacPluginState& s) {
    s.soon = std::any_of(s.requests.begin(), s.requests.end(), [](const auto& one) { return one.second.phase == HVAC_ASKED; });
    if (s.soon) rt::process_timers().send_after(200, node, "soon");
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
    } else if (what == "soon") {
        look(*this, s);
        soon(*this, s);
    } else if (what == "listeners") {
        broadcast_events_hvac_state(s.now);
    } else if (unsigned number = 0, at = 0; std::sscanf(info, "send %u %n", &number, reinterpret_cast<int*>(&at)) == 1) {
        send(s, number, info + at);
        look(*this, s);
        if (!s.soon) soon(*this, s);
    }
}

HvacState HvacPlugin::handle_call(const HvacNow&, HvacPluginState& s) { return s.now; }
HvacAnswer HvacPlugin::handle_call(const HvacSet& m, HvacPluginState& s) { return ask(*this, s, m.zone, What::Set, [&](auto) { return tenth(m.celsius); }); }
HvacAnswer HvacPlugin::handle_call(const HvacWarmer& m, HvacPluginState& s) {
    return ask(*this, s, m.zone, What::Set, [](auto is) { return is && *is < Most[0] ? std::optional(std::max(Least[0], std::min(*is + Step, Most[0]))) : std::nullopt; });
}
HvacAnswer HvacPlugin::handle_call(const HvacCooler& m, HvacPluginState& s) {
    return ask(*this, s, m.zone, What::Set, [](auto is) { return is && *is > Least[0] ? std::optional(std::min(Most[0], std::max(*is - Step, Least[0]))) : std::nullopt; });
}
HvacAnswer HvacPlugin::handle_call(const HvacFan& m, HvacPluginState& s) { return ask(*this, s, m.zone, What::Fan, [&](auto) { return float(m.percent); }); }

}  // namespace system_hvac
