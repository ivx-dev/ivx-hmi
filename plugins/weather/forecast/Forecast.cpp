#include "Forecast.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

#include <nlohmann/json.hpp>

namespace ivx::weather {
namespace {

using Json = nlohmann::json;

// "2026-12-23T22:00:00Z", and nothing else.
std::optional<int64_t> instant(const std::string& text) {
    std::tm t{};
    int end = 0;
    if (std::sscanf(text.c_str(), "%4d-%2d-%2dT%2d:%2d:%2dZ%n", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour,
                    &t.tm_min, &t.tm_sec, &end) != 6 || end != 20 || text.size() != 20)
        return {};
    t.tm_year -= 1900;
    t.tm_mon -= 1;
    const std::tm asked = t;
    const int64_t at = timegm(&t);  // it carries 31 February over: compare
    if (t.tm_mon != asked.tm_mon || t.tm_mday != asked.tm_mday || t.tm_hour != asked.tm_hour ||
        t.tm_min != asked.tm_min || t.tm_sec != asked.tm_sec)
        return {};
    return at;
}

const Json* member(const Json* in, const char* name) {
    if (!in || !in->is_object()) return nullptr;
    const auto it = in->find(name);
    return it == in->end() ? nullptr : &*it;
}

std::optional<double> number(const Json* in, const char* name, double low, double high) {
    const Json* value = member(in, name);
    if (!value || !value->is_number()) return {};
    const double v = value->get<double>();
    if (!(v >= low && v <= high)) return {};
    return v;
}

std::tm local(int64_t at) {
    const std::time_t t = at;
    std::tm out{};
    localtime_r(&t, &out);
    return out;
}

int64_t end(const std::vector<Step>& steps, size_t i) {
    if (i + 1 < steps.size()) return steps[i + 1].at;
    return steps[i].at + std::max(steps[i].hours, 1) * 3600;
}

}  // namespace

std::vector<Step> read(const std::string& body, std::string& why) {
    why.clear();
    if (body.size() > kMaxBody) {
        why = "the forecast is too long";
        return {};
    }
    const Json all = Json::parse(body, nullptr, false);
    const Json* series = member(member(&all, "properties"), "timeseries");
    if (!series || !series->is_array() || series->empty()) {
        why = "the answer is no forecast";
        return {};
    }
    std::vector<Step> steps;
    for (const Json& one : *series) {
        if (steps.size() == kMaxSteps) break;
        const Json* time = member(&one, "time");
        const Json* data = member(&one, "data");
        const Json* details = member(member(data, "instant"), "details");
        const auto at = time && time->is_string() ? instant(time->get<std::string>()) : std::nullopt;
        const auto celsius = number(details, "air_temperature", -90, 60);
        if (!at || !celsius || (!steps.empty() && *at <= steps.back().at)) {
            why = "step " + std::to_string(steps.size() + 1) + " of the forecast cannot be read";
            return {};
        }
        Step step{.at = *at, .celsius = *celsius, .wind = number(details, "wind_speed", 0, 150)};
        step.from = number(details, "wind_from_direction", 0, 360);
        step.dew = number(details, "dew_point_temperature", -120, 60);
        step.humidity = number(details, "relative_humidity", 0, 105);  // a little over 100 is measured, too
        step.cloud = number(details, "cloud_area_fraction", 0, 100);
        step.low = number(details, "cloud_area_fraction_low", 0, 100);
        step.pressure = number(details, "air_pressure_at_sea_level", 800, 1100);
        for (const auto& [name, hours] : {std::pair{"next_1_hours", 1}, std::pair{"next_6_hours", 6}}) {
            const Json* next = member(data, name);
            if (!next) continue;
            step.hours = hours;
            if (const Json* symbol = member(member(next, "summary"), "symbol_code"); symbol && symbol->is_string())
                step.symbol = symbol->get<std::string>();
            step.rain = number(member(next, "details"), "precipitation_amount", 0, 1000);
            step.chance = number(member(next, "details"), "probability_of_precipitation", 0, 100);
            break;
        }
        steps.push_back(std::move(step));
    }
    return steps;
}

std::string_view condition(std::string_view symbol) {
    const std::string_view base = symbol.substr(0, symbol.find('_'));
    const auto has = [&](std::string_view word) { return base.find(word) != base.npos; };
    if (base == "clearsky") return "clear";
    if (base == "fair") return "mostly clear";
    if (base == "partlycloudy") return "partly cloudy";
    if (base == "cloudy") return "cloudy";
    if (base == "fog") return "fog";
    if (has("thunder")) return "thunderstorms";
    if (has("sleet")) return "sleet";
    if (has("snow")) return base.starts_with("heavy") ? "heavy snow" : "snow";
    if (has("rain")) return base.starts_with("heavy") ? "heavy rain" : base.starts_with("light") ? "light rain" : "rain";
    return "";
}

const Step* current(const std::vector<Step>& steps, int64_t now) {
    for (size_t i = 0; i < steps.size(); ++i)
        if (now >= steps[i].at && now < end(steps, i)) return &steps[i];
    return nullptr;
}

std::vector<Step> ahead(const std::vector<Step>& steps, int64_t now, size_t count) {
    size_t first = 0;
    while (first < steps.size() && end(steps, first) <= now) ++first;
    const auto from = steps.begin() + first;
    return {from, from + std::min(count, steps.size() - first)};
}

double feels(const Step& step) {
    const double t = step.celsius, wind = step.wind.value_or(0) * 3.6;  // km/h
    if (t <= 10 && wind > 4.8) {  // Environment Canada and the US NWS, 2001
        const double v = std::pow(wind, 0.16);
        return 13.12 + 0.6215 * t - 11.37 * v + 0.3965 * t * v;
    }
    if (t >= 27 && step.humidity) {  // Rothfusz, NWS SR 90-23, in °F; it holds from 40 % on, and never cools
        const double f = t * 1.8 + 32, h = *step.humidity;
        if (h < 40) return t;
        const double index = -42.379 + 2.04901523 * f + 10.14333127 * h - 0.22475541 * f * h - 6.83783e-3 * f * f -
                             5.481717e-2 * h * h + 1.22874e-3 * f * f * h + 8.5282e-4 * f * h * h - 1.99e-6 * f * f * h * h;
        return std::max(t, (index - 32) / 1.8);
    }
    return t;
}

Moment moment(int64_t at) {
    const std::tm t = local(at);
    return {t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min};
}

std::string_view when(int64_t at, int64_t now) {
    static constexpr std::string_view names[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    const auto count = [](std::tm t) {  // by the calendar: a day of the change of the clock has not 24 hours
        t.tm_hour = t.tm_min = t.tm_sec = 0;
        return int64_t(timegm(&t)) / 86400;
    };
    const std::tm day = local(at);
    const auto ahead = count(day) - count(local(now));
    return ahead <= 0 ? "today" : ahead == 1 ? "tomorrow" : ahead < 7 ? names[day.tm_wday] : ahead == 7 ? "in a week" : "";
}

std::vector<Day> days(const std::vector<Step>& steps, int64_t now, size_t count) {
    struct Sum {
        Day day;
        std::vector<std::pair<std::string_view, int>> seen;  // in the order of the day: the first of equals wins
        std::string_view noon;
    };
    std::vector<Sum> sums;
    for (size_t i = 0; i < steps.size(); ++i) {
        const Step& step = steps[i];
        if (end(steps, i) <= now) continue;
        // The step that holds now began before it, at midnight perhaps yesterday: it counts for today.
        const std::tm t = local(std::max(step.at, now));
        if (sums.empty() || sums.back().day.day != t.tm_mday || sums.back().day.month != t.tm_mon + 1) {
            if (sums.size() == count) break;
            sums.push_back({.day = {.year = t.tm_year + 1900, .month = t.tm_mon + 1, .day = t.tm_mday, .at = std::max(step.at, now),
                                    .low = step.celsius, .high = step.celsius}});
        }
        Sum& sum = sums.back();
        sum.day.low = std::min(sum.day.low, step.celsius);
        sum.day.high = std::max(sum.day.high, step.celsius);
        sum.day.rain += step.rain.value_or(0);
        const std::string_view words = condition(step.symbol);
        if (words.empty()) continue;
        if (sum.noon.empty() && t.tm_hour >= 11 && t.tm_hour <= 13) sum.noon = words;
        const auto it = std::find_if(sum.seen.begin(), sum.seen.end(), [&](auto& s) { return s.first == words; });
        if (it == sum.seen.end()) sum.seen.emplace_back(words, std::max(step.hours, 1));
        else it->second += std::max(step.hours, 1);
    }
    std::vector<Day> out;
    for (Sum& sum : sums) {
        const auto most = std::max_element(sum.seen.begin(), sum.seen.end(),
                                           [](auto& a, auto& b) { return a.second < b.second; });
        sum.day.condition = !sum.noon.empty() ? sum.noon : most != sum.seen.end() ? most->first : std::string_view();
        out.push_back(sum.day);
    }
    return out;
}

const Step* nextWet(const std::vector<Step>& steps, int64_t now, int hours) {
    for (size_t i = 0; i < steps.size(); ++i) {
        if (end(steps, i) <= now) continue;
        if (steps[i].at >= now + int64_t{hours} * 3600) break;
        if (steps[i].rain.value_or(0) >= 0.1) return &steps[i];
    }
    return nullptr;
}

}  // namespace ivx::weather
