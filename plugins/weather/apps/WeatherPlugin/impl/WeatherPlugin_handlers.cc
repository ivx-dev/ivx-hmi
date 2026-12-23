// The weather's process: messages in, messages out. What the weather does is //forecast.
#include "lib/WeatherPlugin.hh"

#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"
#include "model.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <string_view>

namespace system_weather {
namespace {

namespace rt = ::theia::runtime;
using namespace system_ivx_plugin;
namespace w = ivx::weather;

int64_t running() {  // s; a car's date may jump, this does not
    using namespace std::chrono;
    return duration_cast<seconds>(steady_clock::now().time_since_epoch()).count();
}

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }  // ASCII only

WeatherPhase wire(w::State s) {
    switch (s) {
    case w::State::Off: return WEATHER_OFF;
    case w::State::NoPlace: return WEATHER_NO_PLACE;
    case w::State::Loading: return WEATHER_LOADING;
    case w::State::Ready: return WEATHER_READY;
    case w::State::Unreachable: return WEATHER_UNREACHABLE;
    }
    return WEATHER_PHASE_UNKNOWN;
}

void put(system_weather_WeatherStep& to, const w::Step& from) {
    const auto begins = w::moment(from.at);
    to.month = static_cast<uint32_t>(begins.month);
    to.day = static_cast<uint32_t>(begins.day);
    to.hour = static_cast<uint32_t>(begins.hour);
    to.minute = static_cast<uint32_t>(begins.minute);
    to.hours = static_cast<uint32_t>(from.hours);
    to.celsius = static_cast<float>(from.celsius);
    put(to.words, w::condition(from.symbol));
    if (from.rain) to.rain[to.rain_count++] = static_cast<float>(*from.rain);
    if (from.wind) to.wind[to.wind_count++] = static_cast<float>(*from.wind);
}

void put(system_weather_WeatherDay& to, const w::Day& from) {
    to.year = static_cast<uint32_t>(from.year);
    to.month = static_cast<uint32_t>(from.month);
    to.day = static_cast<uint32_t>(from.day);
    to.low = static_cast<float>(from.low);
    to.high = static_cast<float>(from.high);
    to.rain = static_cast<float>(from.rain);
    put(to.words, from.condition);
}

template <class M> void stamp(M& m, const WeatherPluginState& s) {
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
}

WeatherState whole(const WeatherPluginState& s) {
    WeatherState m{};
    stamp(m, s);
    m.phase = wire(s.source.state(running()));
    m.stand_in = s.standIn;
    const auto& steps = s.source.steps(running());
    const int64_t now = std::time(nullptr);
    if (const auto* step = w::current(steps, now)) {
        put(m.now[m.now_count++], *step);
        for (const auto& day : w::days(steps, now, 1)) put(m.today[m.today_count++], day);
    }
    return m;
}

// Two states that say the same are one: the view and Nina are told of a change only.
std::string words(const WeatherState& m) {
    std::string out = std::to_string(m.phase) + (m.stand_in ? "|stand-in" : "");
    if (m.now_count) out += '|' + std::to_string(m.now[0].day) + '|' + std::to_string(m.now[0].hour) + '|' + std::to_string(m.now[0].celsius) + '|' + m.now[0].words;
    if (m.today_count) out += '|' + std::to_string(m.today[0].day) + '|' + std::to_string(m.today[0].low) + '|' +
                              std::to_string(m.today[0].high) + '|' + std::to_string(m.today[0].rain) + '|' + m.today[0].words;
    return out;
}

// Where the car is, of the Vehicle Observer. Only after the person's yes: before it this process does not know either.
void place(WeatherPluginState& s) {
    const auto now = running();
    if (!s.sendArea || now < s.askPlace) return;
    std::optional<w::Area> area;
    if (!s.vehicle) {
        auto vehicle = std::make_unique<netgraph::VehicleObserverRef>();
        if (vehicle->connect(100)) s.vehicle = std::move(vehicle);
    }
    if (s.vehicle) {
        const auto r = rt::call<CarArea>(*s.vehicle, CarAreaGet{}, 0, 200);
        if (r.tag != rt::CallTag::Reply) {
            s.vehicle.reset();
        } else if (r.reply.cell_count) {
            area = w::Area{r.reply.cell[0].latitude_tenths, r.reply.cell[0].longitude_tenths};
            s.standIn = r.reply.source == system_vehicle_observer_CarAreaSource_CarAreaSource_CAR_AREA_STAND_IN;
        }
    }
    s.source.place(area, now);
    s.askPlace = now + (area ? 60 : 5);
}

}  // namespace

void WeatherPlugin::init(WeatherPluginState& s) {
    s.start = ivx::plugin::newStart();
    s.told = words(whole(s));
    pg_watch<WeatherState>([this] { rt::post_info(*this, "listeners"); });
    const ivx::plugin::Identity me{tipc_instance(), "weather", s.start, "0.1.0", ivx::plugin::Model};
    s.core = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, me);
    s.nina = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Nina, me);
    rt::post_info(*this, "tick");
}

static void tell(WeatherPlugin& node, WeatherPluginState& s) {
    auto m = whole(s);
    auto said = words(m);
    if (said == s.told) return;
    s.told = std::move(said);
    m.stamp.revision = ++s.revision;
    node.broadcast_events_weather_state(m);
    if (s.nina) s.nina->changed(m.stamp.revision);
}

void WeatherPlugin::handle_info(const char* info, WeatherPluginState& s) {
    const std::string_view what = info;
    if (what == "tick") {
        place(s);
        // Here the requests go out (README.md, "Not there yet").
        tell(*this, s);
        rt::process_timers().send_after(1000, *this, "tick");
    } else if (what == "listeners") {
        broadcast_events_weather_state(whole(s));
    }
}

WeatherState WeatherPlugin::handle_call(const WeatherNow&, WeatherPluginState& s) { return whole(s); }

WeatherForecast WeatherPlugin::handle_call(const WeatherAhead&, WeatherPluginState& s) {
    WeatherForecast m{};
    stamp(m, s);
    m.phase = wire(s.source.state(running()));
    m.stand_in = s.standIn;
    const auto& steps = s.source.steps(running());
    if (steps.empty()) return m;
    m.age_minutes = static_cast<uint32_t>(s.source.age(running()) / 60);
    const int64_t now = std::time(nullptr);
    if (const auto* first = w::current(steps, now))
        for (const auto* step = first; step != steps.data() + steps.size() && m.steps_count < std::size(m.steps); ++step)
            put(m.steps[m.steps_count++], *step);
    for (const auto& day : w::days(steps, now, std::size(m.days))) put(m.days[m.days_count++], day);
    return m;
}

static WeatherSettingsAnswer settings(const WeatherPluginState& s, PluginReason reason) {
    WeatherSettingsAnswer m{};
    m.reason = reason;
    m.has_settings = true;
    m.settings.send_area = s.sendArea;
    m.has_state = true;
    m.state = whole(s);
    return m;
}

WeatherSettingsAnswer WeatherPlugin::handle_call(const WeatherSettingsGet&, WeatherPluginState& s) { return settings(s, PLUGIN_OK); }

WeatherSettingsAnswer WeatherPlugin::handle_call(const WeatherSettingsSet& m, WeatherPluginState& s) {
    if (!m.has_settings) return settings(s, PLUGIN_INVALID);  // a no that nobody said would forget the forecast
    s.sendArea = m.settings.send_area;
    s.source.allow(s.sendArea, running());
    s.askPlace = 0;
    if (!s.sendArea) s.standIn = false;
    tell(*this, s);
    return settings(s, PLUGIN_OK);
}

}  // namespace system_weather
