// The weather's node in IVI Core: its messages, as what the QML reads.
#include "lib/WeatherView.hh"

#include "SettingsView.h"
#include "lib/ivx_plugin_codecs.hh"
#include "settings.hh"

namespace system_weather {
namespace {

namespace rt = ::theia::runtime;

QString word(WeatherPhase p) {
    switch (p) {
    case WEATHER_OFF: return "off";
    case WEATHER_NO_PLACE: return "noPlace";
    case WEATHER_LOADING: return "loading";
    case WEATHER_READY: return "ready";
    case WEATHER_UNREACHABLE: return "unreachable";
    default: return {};  // of a later weather
    }
}

QString word(system_ivx_plugin::PluginLink l) {
    using namespace system_ivx_plugin;
    switch (l) {
    case PLUGIN_LINK_WELL: return "well";
    case PLUGIN_LINK_UNSET: return "unset";
    case PLUGIN_LINK_UNREACHABLE: return "unreachable";
    case PLUGIN_LINK_REFUSED: return "refused";
    default: return {};
    }
}

}  // namespace

std::optional<WeatherState> WeatherInView::read(Ref& plugin) {
    const auto r = rt::call<WeatherState>(plugin, WeatherNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap WeatherInView::map(const State& s) {
    QVariantMap out{{"phase", word(s.phase)}, {"link", word(s.stamp.link)}, {"standIn", s.stand_in}, {"invented", s.invented}};
    if (s.now_count) {
        out["celsius"] = s.now[0].celsius;
        out["words"] = QString::fromUtf8(s.now[0].words);
    }
    if (s.today_count) {
        out["low"] = s.today[0].low;
        out["high"] = s.today[0].high;
        out["rain"] = s.today[0].rain;
    }
    return out;
}

std::optional<QVariantMap> WeatherInView::act(Ref& plugin, const ivx::ViewCall& call, const Tell&) {
    if (ivx::isSettings(call))
        return ivx::settings<WeatherSettingsGet, WeatherSettingsSet, WeatherSettingsNow, WeatherSettingsAnswer>(plugin, call);
    if (call.operation != QLatin1String("ahead")) return QVariantMap{{"done", false}};
    const auto r = rt::call<WeatherForecast>(plugin, WeatherAhead{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    QVariantList steps, days;
    for (size_t i = 0; i < r.reply.steps_count; ++i) {
        const auto& s = r.reply.steps[i];
        QVariantMap one{{"time", QString::asprintf("%02u:%02u", s.hour, s.minute)}, {"celsius", s.celsius}, {"words", QString::fromUtf8(s.words)}};
        if (s.rain_count) one["rain"] = s.rain[0];
        steps.append(one);
    }
    for (size_t i = 0; i < r.reply.days_count; ++i) {
        const auto& d = r.reply.days[i];
        days.append(QVariantMap{{"year", d.year}, {"month", d.month}, {"day", d.day}, {"low", d.low}, {"high", d.high}, {"rain", d.rain},
                                {"words", QString::fromUtf8(d.words)}});
    }
    return QVariantMap{{"done", true}, {"steps", steps}, {"days", days}};
}

void WeatherView::init(WeatherViewState& s) { s.view.init(*this); }
void WeatherView::handle_cast(const WeatherState& m, WeatherViewState& s) { s.view.event(m); }
void WeatherView::handle_info(const char* info, WeatherViewState& s) { s.view.info(*this, info); }

}  // namespace system_weather
