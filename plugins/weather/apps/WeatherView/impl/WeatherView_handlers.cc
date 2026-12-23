// The weather's node in IVI Core: its messages, as what the QML reads.
#include "lib/WeatherView.hh"

#include "lib/ivx_plugin_codecs.hh"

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

}  // namespace

std::optional<WeatherState> WeatherInView::read(Ref& plugin) {
    const auto r = rt::call<WeatherState>(plugin, WeatherNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap WeatherInView::map(const State& s) {
    QVariantMap out{{"phase", word(s.phase)}, {"standIn", s.stand_in}};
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

std::optional<QVariantMap> WeatherInView::act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell) {
    if (call.operation != QLatin1String("sendArea") || !call.arguments.contains("yes")) return QVariantMap{{"done", false}};
    WeatherSettingsSet m{};
    m.has_settings = true;
    m.settings.send_area = call.arguments["yes"].toBool();
    const auto r = rt::call<WeatherSettingsAnswer>(plugin, m, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    tell(r.reply.state);
    return QVariantMap{{"done", r.reply.reason == system_ivx_plugin::PLUGIN_OK}};
}

void WeatherView::init(WeatherViewState& s) { s.view.init(*this); }
void WeatherView::handle_cast(const WeatherState& m, WeatherViewState& s) { s.view.event(m); }
void WeatherView::handle_info(const char* info, WeatherViewState& s) { s.view.info(*this, info); }

}  // namespace system_weather
