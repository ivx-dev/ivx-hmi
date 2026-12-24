// The weather's node in IVI Core: its messages, as what the QML reads.
#include "lib/WeatherView.hh"

#include "SettingsView.h"
#include <QDateTime>
#include <QTimeZone>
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
    case WEATHER_NOT_SET_UP: return "notSetUp";
    default: return {};  // of a later weather
    }
}

// What Nina Live's weather card reads (nina-kiosk nina-weather.js, the event weather_series): its names, and a value that
// is not known is not there. Snow in cm is not Met.no's to give.
std::optional<QVariantMap> series(WeatherInView::Ref& plugin) {
    const auto r = rt::call<WeatherSeries>(plugin, WeatherSeriesGet{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    QVariantList hours;
    for (size_t i = 0; i < r.reply.points_count; ++i) {
        const auto& p = r.reply.points[i];
        QVariantMap h{{"t", QDateTime::fromSecsSinceEpoch(qint64(p.at), QTimeZone::UTC).toString(Qt::ISODate)}, {"temp", p.celsius}, {"feels", p.feels}};
        if (p.hours) h["h"] = p.hours;
        if (*p.symbol) h["sym"] = QString::fromUtf8(p.symbol);
        if (p.dew_count) h["dew"] = p.dew[0];
        if (p.humidity_count) h["hum"] = p.humidity[0];
        if (p.cloud_count) h["cloud"] = p.cloud[0];
        if (p.low_count) h["low"] = p.low[0];
        if (p.pressure_count) h["pres"] = p.pressure[0];
        if (p.wind_count) h["wind"] = p.wind[0];
        if (p.from_count) h["dir"] = p.from[0];
        if (p.rain_count) h["rain"] = p.rain[0];
        if (p.chance_count) h["pop"] = p.chance[0];
        hours.append(h);
    }
    QVariantMap out{{"done", true}, {"hours", hours}, {"invented", r.reply.invented}, {"standIn", r.reply.stand_in},
                    {"source", r.reply.invented ? "Stand-in: not a real forecast" : "MET Norway (api.met.no), CC BY 4.0"}};
    if (r.reply.place_count) {
        out["lat"] = r.reply.place[0].latitude_tenths / 10.0;
        out["lon"] = r.reply.place[0].longitude_tenths / 10.0;
    }
    return out;
}

}  // namespace

std::optional<WeatherState> WeatherInView::read(Ref& plugin) {
    const auto r = rt::call<WeatherState>(plugin, WeatherNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap WeatherInView::map(const State& s) {
    QVariantMap out{{"phase", word(s.phase)}, {"standIn", s.stand_in}, {"invented", s.invented}};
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
    if (call.operation == QLatin1String("series")) return series(plugin);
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
