// The weather's process: messages in, messages out. What the weather does is //forecast.
#include "lib/WeatherPlugin.hh"

#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"
#include "model.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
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

// Without somebody to name, the service cannot be asked: neither off nor unreachable, since no yes and no waiting helps.
WeatherPhase phase(const WeatherPluginState& s) { return s.get ? wire(s.source.state(running())) : WEATHER_NOT_SET_UP; }

// A yes that is missing is the phase's to say.
PluginLink link(const WeatherPluginState& s) {
    if (!s.get) return PLUGIN_LINK_UNSET;
    switch (s.source.service()) {
    case w::Service::Untried: return PLUGIN_LINK_UNKNOWN;
    case w::Service::Well: return PLUGIN_LINK_WELL;
    case w::Service::Unreachable: return PLUGIN_LINK_UNREACHABLE;
    case w::Service::Refuses: return PLUGIN_LINK_REFUSED;
    }
    return PLUGIN_LINK_UNKNOWN;
}

template <class M> void stamp(M& m, const WeatherPluginState& s) {
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
    m.stamp.link = link(s);
}

WeatherState whole(const WeatherPluginState& s) {
    WeatherState m{};
    stamp(m, s);
    m.phase = phase(s);
    m.stand_in = s.standIn;
    m.invented = s.invented;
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
    std::string out = std::to_string(m.phase) + '|' + std::to_string(m.stamp.link) + (m.stand_in ? "|stand-in" : "");
    if (m.now_count) out += '|' + std::to_string(m.now[0].day) + '|' + std::to_string(m.now[0].hour) + '|' + std::to_string(m.now[0].celsius) + '|' + m.now[0].words;
    if (m.today_count) out += '|' + std::to_string(m.today[0].day) + '|' + std::to_string(m.today[0].low) + '|' +
                              std::to_string(m.today[0].high) + '|' + std::to_string(m.today[0].rain) + '|' + m.today[0].words;
    return out;
}

// Where the car is, of the Vehicle Observer. Only after the person's yes: before it this process does not know either.
void place(WeatherPluginState& s) {
    const auto now = running();
    if (!s.settings->now().send_area || now < s.askPlace) return;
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

constexpr std::string_view Service = "https://api.met.no";

std::string header(const ivx::net::Answer& a, const char* name) {
    const auto h = a.headers.find(name);
    return h == a.headers.end() ? std::string() : h->second;
}

// How the service reaches whoever runs this, which its terms ask for: an address or a page, of the image's setting.
std::string contact() {
    const char* said = std::getenv("IVX_WEATHER_CONTACT");
    const std::string who = said ? said : "";
    const bool good = who.size() <= 100 && std::all_of(who.begin(), who.end(), [](char c) { return c > ' ' && c < 127; });
    return good ? who : "";
}

WeatherSettingsNow set(const WeatherPluginState& s) {
    WeatherSettingsNow m{};
    stamp(m, s);
    s.settings->tell(m);
    return m;
}

}  // namespace

void WeatherPlugin::init(WeatherPluginState& s) {
    s.start = ivx::plugin::newStart();
    s.settings = std::make_unique<ivx::plugin::Settings<WeatherSettings>>("weather");
    for (const auto& line : s.settings->said()) rt::process_logger().warn(line);
    s.source.allow(s.settings->now().send_area, running());
    // For tests and the emulator: a server of their own in place of the service, "http://127.0.0.1:PORT".
    const char* standIn = std::getenv("IVX_WEATHER_FROM");
    const std::string who = contact();
    s.invented = standIn;
    s.from = standIn ? standIn : std::string(Service);
    if (standIn || !who.empty())
        s.get = std::make_unique<ivx::net::Get>("ivx-weather/0.1" + (who.empty() ? "" : " " + who), std::vector{s.from.substr(s.from.find("://") + 3)},
                                                standIn ? "http" : "https");
    if (standIn) rt::process_logger().warn("STAND-IN: the forecast is an invented one, from " + s.from);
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

static void ask(WeatherPlugin& node, WeatherPluginState& s) {
    const auto request = s.source.due(running());
    if (!request) return;
    if (!s.get) {
        s.source.take(request->number, {}, running());
        rt::process_logger().warn("the weather service is not asked: IVX_WEATHER_CONTACT names nobody it could reach");
        return;
    }
    ivx::net::Headers headers;
    if (!request->modifiedSince.empty()) headers["if-modified-since"] = request->modifiedSince;
    s.get->ask(s.from + request->url.substr(Service.size()), headers, [&node, &s, number = request->number](ivx::net::Answer a) {
        {
            const std::lock_guard lock(s.mutex);
            s.came.emplace_back(number, std::move(a));
        }
        rt::post_info(node, "came");
    });
}

static void take(WeatherPluginState& s) {
    std::deque<std::pair<uint64_t, ivx::net::Answer>> came;
    {
        const std::lock_guard lock(s.mutex);
        came.swap(s.came);
    }
    for (auto& [number, a] : came) {
        w::Answer answer;
        if (a.what == ivx::net::Answer::Answered)
            answer = {int(a.status), std::move(a.body), header(a, "date"), header(a, "expires"), header(a, "last-modified")};
        s.source.take(number, answer, running());
        if (!s.source.why().empty()) rt::process_logger().warn(s.source.why() + (a.problem.empty() ? "" : ": " + a.problem));
    }
}

void WeatherPlugin::handle_info(const char* info, WeatherPluginState& s) {
    const std::string_view what = info;
    if (what == "tick") {
        place(s);
        ask(*this, s);
        tell(*this, s);
        rt::process_timers().send_after(1000, *this, "tick");
    } else if (what == "came") {
        take(s);
        s.told.clear();  // the hours ahead may be others, though now is the same
        tell(*this, s);
    } else if (what == "listeners") {
        broadcast_events_weather_state(whole(s));
    }
}

WeatherState WeatherPlugin::handle_call(const WeatherNow&, WeatherPluginState& s) { return whole(s); }

WeatherForecast WeatherPlugin::handle_call(const WeatherAhead&, WeatherPluginState& s) {
    WeatherForecast m{};
    stamp(m, s);
    m.phase = phase(s);
    m.stand_in = s.standIn;
    m.invented = s.invented;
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

WeatherSeries WeatherPlugin::handle_call(const WeatherSeriesGet&, WeatherPluginState& s) {
    WeatherSeries m{};
    stamp(m, s);
    m.phase = phase(s);
    m.stand_in = s.standIn;
    m.invented = s.invented;
    const auto one = [](auto& to, pb_size_t& count, const std::optional<double>& from) {
        if (from) to[count++] = static_cast<float>(*from);
    };
    for (const auto& step : w::ahead(s.source.steps(running()), std::time(nullptr), std::size(m.points))) {
        auto& p = m.points[m.points_count++];
        p.at = static_cast<uint64_t>(step.at);
        p.hours = static_cast<uint32_t>(step.hours);
        p.celsius = static_cast<float>(step.celsius);
        p.feels = static_cast<float>(w::feels(step));
        one(p.dew, p.dew_count, step.dew);
        one(p.humidity, p.humidity_count, step.humidity);
        one(p.cloud, p.cloud_count, step.cloud);
        one(p.low, p.low_count, step.low);
        one(p.pressure, p.pressure_count, step.pressure);
        one(p.wind, p.wind_count, step.wind);
        one(p.from, p.from_count, step.from);
        one(p.rain, p.rain_count, step.rain);
        one(p.chance, p.chance_count, step.chance);
        put(p.symbol, step.symbol);
    }
    if (const auto& of = s.source.of(); m.points_count && of) m.place[m.place_count++] = {of->latitude, of->longitude};
    return m;
}

WeatherSettingsNow WeatherPlugin::handle_call(const WeatherSettingsGet&, WeatherPluginState& s) { return set(s); }

WeatherSettingsAnswer WeatherPlugin::handle_call(const WeatherSettingsSet& m, WeatherPluginState& s) {
    using Set = ivx::plugin::Settings<WeatherSettings>::Set;
    WeatherSettingsAnswer out{};
    const bool was = s.settings->now().send_area;
    const auto done = m.has_settings ? s.settings->set(m.settings) : Set::Wrong;  // a no that nobody said would forget the forecast
    out.reason = done == Set::Done ? PLUGIN_OK : done == Set::Wrong ? PLUGIN_INVALID : PLUGIN_REFUSED;
    put(out.wrong, s.settings->wrong());
    const bool yes = s.settings->now().send_area;
    if (yes != was) {
        s.source.allow(yes, running());
        s.askPlace = 0;
        s.standIn = false;
    }
    if (done == Set::Done) {
        s.told.clear();  // so that every panel reads them again
        tell(*this, s);
    }
    out.has_now = true;
    out.now = set(s);
    return out;
}

}  // namespace system_weather
