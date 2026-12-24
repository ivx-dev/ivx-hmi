#include "lib/TestAirPlugin.hh"

#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"
#include "model.h"

#include <cstdio>
#include <string_view>

namespace system_test_air {
namespace {

namespace rt = ::theia::runtime;
using namespace system_ivx_plugin;
using State = TestAirPluginState;

constexpr int Answers = 300, Silent = 1500;  // ms until the car says yes or no; and until it is taken to say nothing
enum { Temperature, Fan };

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }

AirPhase& phase(system_test_air_AirZone& z, int setting) { return setting == Fan ? z.fan_phase : z.set_phase; }

AirAnswer answer(PluginReason reason, const State& s) {
    AirAnswer m{};
    m.reason = reason;
    m.has_state = true;
    m.state = s.now;
    return m;
}

AirAnswer changed(TestAirPlugin& node, State& s) {
    ++s.now.stamp.revision;
    node.broadcast_events_air_state(s.now);
    s.nina->changed(s.now.stamp.revision);
    return answer(PLUGIN_OK, s);
}

int zone(const State& s, std::string_view name) {
    for (size_t i = 0; i < s.now.zones_count; ++i)
        if (name == s.now.zones[i].name) return int(i);
    return -1;
}

// Whoever turns it himself is not asking: what was asked before is over, whatever had become of it.
void overtake(State& s, int at, int setting) {
    ++s.open[at][setting].number;
    auto& was = phase(s.now.zones[at], setting);
    if (was != AIR_NONE) was = AIR_OVERTAKEN;
}

// The request goes to the car. It is asked before this is answered, so nobody reads the end of the one before it as its own.
AirAnswer ask(TestAirPlugin& node, State& s, const char* name, int setting, int32_t wanted, int32_t least, int32_t most) {
    const int at = zone(s, name);
    if (at < 0) return answer(PLUGIN_NO_SUCH, s);
    if (wanted < least || wanted > most) return answer(PLUGIN_INVALID, s);
    auto& open = s.open[at][setting];
    ++open.number;
    open.wanted = wanted;
    phase(s.now.zones[at], setting) = AIR_ASKED;
    s.now.zones[at].problem = AIR_PROBLEM_NONE;
    char info[48];
    std::snprintf(info, sizeof info, "car %d %d %u", at, setting, unsigned(open.number));
    rt::process_timers().send_after(s.takes == AIR_NOT_SEEN ? Silent : Answers, node, info);
    return changed(node, s);
}

}  // namespace

void TestAirPlugin::init(State& s) {
    s.start = ivx::plugin::newStart();
    s.takes = AIR_CONFIRMED;
    s.now.has_stamp = true;
    put(s.now.stamp.start, s.start);
    s.now.stamp.revision = 1;
    for (const char* name : {"driver", "passenger", "rear"}) {
        auto& z = s.now.zones[s.now.zones_count++];
        put(z.name, name);
        z.power = AIR_ON;
        z.set_celsius = 21;
        z.fan_percent = 40;
    }
    pg_watch<AirState>([this] { rt::post_info(*this, "listeners"); });
    const ivx::plugin::Identity me{tipc_instance(), "test-air", s.start, "0.1.0", ivx::plugin::Model};
    s.core = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, me);
    s.nina = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Nina, me);
}

void TestAirPlugin::handle_info(const char* info, State& s) {
    int at = 0, setting = 0;
    unsigned number = 0;
    if (std::string_view(info) == "listeners") return broadcast_events_air_state(s.now);
    if (std::sscanf(info, "car %d %d %u", &at, &setting, &number) != 3 || number != s.open[at][setting].number) return;
    auto& z = s.now.zones[at];
    phase(z, setting) = s.takes;
    if (s.takes == AIR_REFUSED) z.problem = AIR_READ_ONLY;
    if (s.takes == AIR_CONFIRMED) {
        (setting == Fan ? z.fan_percent : z.set_celsius) = s.open[at][setting].wanted;
        z.power = AIR_ON;
    }
    changed(*this, s);
}

AirState TestAirPlugin::handle_call(const AirNow&, State& s) { return s.now; }
AirAnswer TestAirPlugin::handle_call(const AirSet& m, State& s) { return ask(*this, s, m.zone, Temperature, m.celsius, 16, 28); }
AirAnswer TestAirPlugin::handle_call(const AirFan& m, State& s) { return ask(*this, s, m.zone, Fan, m.percent, 0, 100); }

AirAnswer TestAirPlugin::handle_call(const AirOff& m, State& s) {  // the one deed that is done when it is answered
    const int at = zone(s, m.zone);
    if (at < 0) return answer(PLUGIN_NO_SUCH, s);
    for (int setting : {Temperature, Fan})
        if (phase(s.now.zones[at], setting) == AIR_ASKED) overtake(s, at, setting);
    s.now.zones[at].power = AIR_OFF;
    return changed(*this, s);
}

AirAnswer TestAirPlugin::handle_call(const AirHand& m, State& s) {
    const int at = zone(s, m.zone);
    if (at < 0) return answer(PLUGIN_NO_SUCH, s);
    overtake(s, at, Temperature);
    s.now.zones[at].set_celsius = m.celsius;
    s.now.zones[at].problem = AIR_PROBLEM_NONE;
    s.now.zones[at].power = AIR_ON;
    return changed(*this, s);
}

AirAnswer TestAirPlugin::handle_call(const AirCar& m, State& s) {
    if (m.takes != AIR_CONFIRMED && m.takes != AIR_REFUSED && m.takes != AIR_NOT_SEEN) return answer(PLUGIN_INVALID, s);
    s.takes = m.takes;
    return answer(PLUGIN_OK, s);
}

}  // namespace system_test_air
