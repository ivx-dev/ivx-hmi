// A forecast as Met.no's locationforecast 2.0 gives it, and what a person is told from it.
// Plain functions: no network, no clock, no state. What the service does not give is absent, never zero.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ivx::weather {

struct Step {
    int64_t at = 0;               // Unix seconds
    double celsius = 0;
    std::optional<double> wind;   // m/s
    std::optional<double> from;   // degrees, where the wind comes from
    std::optional<double> dew;    // °C
    std::optional<double> humidity, cloud, low;  // %; low: the clouds near the ground
    std::optional<double> pressure;  // hPa at sea level
    int hours = 0;                // what symbol and rain cover from `at` on: 1, 6, or 0 when there is neither
    std::string symbol;           // Met.no's, "lightrainshowers_day"
    std::optional<double> rain;   // mm over these hours
    std::optional<double> chance; // % that there is any; Met.no gives it for some places only
};

inline constexpr size_t kMaxBody = 1024 * 1024;
inline constexpr size_t kMaxSteps = 200;

// The steps in their order, or none and why. All or nothing: a forecast with a hole is not guessed at.
std::vector<Step> read(const std::string& body, std::string& why);

// In plain words: "partly cloudy", "heavy rain". "" for a symbol we do not know: say nothing of the sky then.
std::string_view condition(std::string_view symbol);

// The step that holds now; nullptr when the forecast does not reach now (or the clock is wrong).
const Step* current(const std::vector<Step>& steps, int64_t now);

// From the step that holds now on, at most `count`: what a graph draws. Empty when the forecast ends before now.
std::vector<Step> ahead(const std::vector<Step>& steps, int64_t now, size_t count);

// What it feels like: the wind chill where that is defined (10 °C and less, wind over 4.8 km/h), the heat index from
// 27 °C on, else the temperature.
double feels(const Step& step);

struct Moment {
    int month = 0, day = 0, hour = 0, minute = 0;  // of the car's time zone
};
Moment moment(int64_t at);

// Which day `at` is, seen from now, as people say it: "today" (also before it), "tomorrow", then "Saturday"; a week from
// now "in a week", for its weekday is today's; after that "".
std::string_view when(int64_t at, int64_t now);

struct Day {
    int year = 0, month = 0, day = 0;  // of the car's time zone
    int64_t at = 0;                    // a moment of it
    double low = 0, high = 0;
    double rain = 0;                   // mm, of the steps that begin on this day
    std::string_view condition;        // of the step nearest to 13:00, as the page draws the day
};
// Today, from now on, and the days after it; at most `count`.
std::vector<Day> days(const std::vector<Step>& steps, int64_t now, size_t count);

// The first step from now on, inside `hours`, with rain or snow; nullptr when there is none.
const Step* nextWet(const std::vector<Step>& steps, int64_t now, int hours);

}  // namespace ivx::weather
