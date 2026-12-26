#include "lib/HvacPlugin.hh"

#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"
#include "Signals.h"
#include "model.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace system_hvac {
namespace {

namespace rt = ::theia::runtime;
using namespace system_ivx_plugin;

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }

float tenth(float celsius) { return std::round(celsius * 10) / 10; }  // the last digit of a sensor is no change

// The climate as the vehicle reports it. A zone of which it reports nothing is not there; none is when it is away.
HvacState read(const HvacPluginState& s) {
    HvacState m{};
    m.stand_in = !s.real;
    if (!s.vehicle) return m;
    const auto now = s.vehicle->now();
    for (size_t i = 0; i < now.size(); ++i) {
        if (!now[i]) continue;
        const auto& signal = signals()[i];
        const auto end = m.zones + m.zones_count;
        const auto z = std::find_if(m.zones, end, [&](const auto& one) { return signal.zone == one.name; });
        if (z == end) put(z->name, signal.zone), ++m.zones_count;
        const float value = now[i]->value;
        if (signal.use == Use::Measured) z->celsius[z->celsius_count++] = tenth(value);
        if (signal.use == Use::Set) z->set_celsius[z->set_celsius_count++] = tenth(value);
        if (signal.use == Use::Fan) z->fan_percent[z->fan_percent_count++] = uint32_t(value);
    }
    return m;
}

enum class What { Set, Fan };
constexpr std::string_view Settings[] = {" set", " fan"};

// The signal of one setting, by its place in signals(), or nothing: this car has none.
std::optional<size_t> signalOf(std::string_view zone, What what) {
    const auto& all = signals();
    const auto one = std::find_if(all.begin(), all.end(), [&](const auto& s) { return s.zone == zone && s.use == (what == What::Fan ? Use::Fan : Use::Set); });
    return one == all.end() ? std::nullopt : std::optional(size_t(one - all.begin()));
}

std::optional<float> reported(const system_hvac_HvacZone& z, What what) {
    if (what == What::Fan) return z.fan_percent_count ? std::optional(float(z.fan_percent[0])) : std::nullopt;
    return z.set_celsius_count ? std::optional(z.set_celsius[0]) : std::nullopt;
}
std::string named(const std::string& zone, What what) { return zone + std::string(Settings[int(what)]); }

using Phase = ivx::vehicle::Requests::Phase;
HvacPhase told(Phase p) {
    switch (p) {
    case Phase::Asked: return HVAC_ASKED;
    case Phase::Confirmed: return HVAC_CONFIRMED;
    case Phase::Refused: return HVAC_REFUSED;
    case Phase::NotSeen: return HVAC_NOT_SEEN;
    case Phase::Overtaken: return HVAC_OVERTAKEN;
    case Phase::None: break;
    }
    return HVAC_NONE;
}

constexpr float Least[] = {16, 0}, Most[] = {28, 100}, Step = 1;

// How far each setting can be moved: our token says what may be set at all, the vehicle where it is.
void reach(const HvacPluginState& s, HvacState& now) {
    for (size_t i = 0; i < now.zones_count; ++i) {
        auto& z = now.zones[i];
        z.air_flow_reach = z.recirculation_reach = z.front_defroster_reach = z.rear_defroster_reach = z.modes_reach = HVAC_FIXED;  // no signal of ours
        for (const auto what : {What::Set, What::Fan}) {
            const auto is = reported(z, what);
            const auto signal = signalOf(z.name, what);
            (what == What::Fan ? z.fan_reach : z.set_reach) =
                !signal || !s.vehicle->settable(*signal) ? HVAC_FIXED
                : !is ? HVAC_REACH_UNKNOWN : *is <= Least[int(what)] ? HVAC_LOWEST : *is >= Most[int(what)] ? HVAC_HIGHEST : HVAC_BETWEEN;
        }
    }
}

// What became of the requests (vehicle/link/Requests.h), by what the vehicle reports now and did before.
void settle(HvacPluginState& s, HvacState& now) {
    std::vector<std::pair<std::string, std::optional<float>>> reports;
    for (size_t i = 0; i < now.zones_count; ++i)
        for (const auto what : {What::Set, What::Fan}) reports.emplace_back(named(now.zones[i].name, what), reported(now.zones[i], what));
    s.requests.settle(reports, std::chrono::steady_clock::now());
    for (size_t i = 0; i < now.zones_count; ++i) {
        auto& z = now.zones[i];
        z.set_phase = told(s.requests.phase(named(z.name, What::Set)));
        z.fan_phase = told(s.requests.phase(named(z.name, What::Fan)));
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
    // What the car keeps itself, and what it says nothing of, is not asked for.
    if (const auto can = what == What::Fan ? z->fan_reach : z->set_reach; can == HVAC_FIXED || can == HVAC_REACH_UNKNOWN) return answer(PLUGIN_REFUSED, s);
    const auto name = named(zone, what);
    const std::optional<float> wanted = wantedOf(s.requests.ahead(name, reported(*z, what)));
    if (!wanted || !(*wanted >= Least[int(what)] && *wanted <= Most[int(what)])) return answer(PLUGIN_INVALID, s);
    const auto number = s.requests.ask(name, *wanted, reported(*z, what), std::chrono::steady_clock::now());
    rt::post_info(node, ("send " + std::to_string(number) + " " + name).c_str());
    tell(node, s, s.now);
    return answer(PLUGIN_OK, s);
}

void send(HvacPluginState& s, uint32_t number, const std::string& name) {
    const auto wanted = s.requests.next(name, number);
    if (!wanted) return;  // another was asked for since: only that one is sent
    const auto space = name.rfind(' ');
    const auto signal = signalOf(std::string_view(name).substr(0, space), name.substr(space) == Settings[int(What::Fan)] ? What::Fan : What::Set);
    using Sent = ivx::vehicle::Broker::Sent;
    const auto sent = signal && s.vehicle ? s.vehicle->set(*signal, *wanted) : Sent::ReadOnly;
    s.requests.sent(name, number, sent == Sent::Taken || sent == Sent::Lost);  // lost: it may have been handed on, and only the vehicle can say
}

// Air flow and the cabin's switches: this plugin has no signal for them, and says so of each zone (`reach`).
HvacAnswer notOurs(const char* zone, const HvacPluginState& s) {
    const auto end = s.now.zones + s.now.zones_count;
    return answer(std::any_of(s.now.zones, end, [&](const auto& z) { return std::string_view(z.name) == zone; }) ? PLUGIN_REFUSED : PLUGIN_NO_SUCH, s);
}

// While something is open the vehicle is asked more often.
void soon(HvacPlugin& node, HvacPluginState& s) {
    s.soon = s.requests.open();
    if (s.soon) rt::process_timers().send_after(200, node, "soon");
}

}  // namespace

void HvacPlugin::init(HvacPluginState& s) {
    s.start = ivx::plugin::newStart();
    s.now.has_stamp = true;
    put(s.now.stamp.start, s.start);
    s.now.stamp.revision = 1;
    pg_watch<HvacState>([this] { rt::post_info(*this, "listeners"); });
    const auto set = [](const char* name) { const char* value = std::getenv(name); return std::string(value ? value : ""); };
    s.real = set("IVX_VEHICLE_KIND") == "vehicle";
    if (const auto address = set("IVX_VEHICLE_BROKER"); !address.empty())
        s.vehicle = std::make_unique<ivx::vehicle::Broker>(
            ivx::vehicle::Broker::To{address, set("IVX_VEHICLE_BROKER_CA"), set("IVX_VEHICLE_BROKER_NAME"), set("IVX_VEHICLE_BROKER_TOKEN"),
                                     set("IVX_VEHICLE_BROKER_ACTUATE")},
            rows(), [this](const std::string& words) { log().info(words.c_str()); });
    else log().warn("no Databroker is named (IVX_VEHICLE_BROKER): nothing is known of the climate");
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
HvacAnswer HvacPlugin::handle_call(const HvacAir& m, HvacPluginState& s) { return notOurs(m.zone, s); }
HvacAnswer HvacPlugin::handle_call(const HvacRecirculation& m, HvacPluginState& s) { return notOurs(m.zone, s); }
HvacAnswer HvacPlugin::handle_call(const HvacFrontDefroster& m, HvacPluginState& s) { return notOurs(m.zone, s); }
HvacAnswer HvacPlugin::handle_call(const HvacRearDefroster& m, HvacPluginState& s) { return notOurs(m.zone, s); }
HvacAnswer HvacPlugin::handle_call(const HvacPower& m, HvacPluginState& s) { return notOurs(m.zone, s); }
HvacAnswer HvacPlugin::handle_call(const HvacAutomatic& m, HvacPluginState& s) { return notOurs(m.zone, s); }
HvacAnswer HvacPlugin::handle_call(const HvacSync& m, HvacPluginState& s) { return notOurs(m.zone, s); }
HvacAnswer HvacPlugin::handle_call(const HvacMaxDefrost& m, HvacPluginState& s) { return notOurs(m.zone, s); }

}  // namespace system_hvac
