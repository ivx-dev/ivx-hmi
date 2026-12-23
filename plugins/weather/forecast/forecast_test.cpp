// What is read from Met.no's answer, and what is said from it.
#include "Forecast.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <sstream>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::weather;

static constexpr int64_t kNoon = 1798027200;  // 2026-12-23T12:00:00Z, a Wednesday
static constexpr int64_t kHour = 3600;

static std::string step(const std::string& time, const std::string& details, const std::string& next = "") {
    return R"({"time":")" + time + R"(","data":{"instant":{"details":{)" + details + "}}" + next + "}}";
}
static std::string next(int hours, const std::string& symbol, const std::string& mm) {
    return R"(,"next_)" + std::to_string(hours) + R"(_hours":{"summary":{"symbol_code":")" + symbol +
           R"("},"details":{"precipitation_amount":)" + mm + "}}";
}
static std::string all(const std::string& steps) {
    return R"({"type":"Feature","properties":{"timeseries":[)" + steps + "]}}";
}
static std::vector<Step> good(const std::string& body) {
    std::string why = "x";
    auto steps = read(body, why);
    if (steps.empty() || !why.empty()) std::fprintf(stderr, "not read: %s\n", why.c_str());
    CHECK(!steps.empty() && why.empty());
    return steps;
}
static void bad(const std::string& body, const char* words) {
    std::string why;
    CHECK(read(body, why).empty());
    if (why.find(words) == why.npos) std::fprintf(stderr, "said: %s\n", why.c_str());
    CHECK(why.find(words) != why.npos);
}

int main(int argc, char** argv) {
    if (argc == 2) {  // by hand: what is said from a real answer
        std::stringstream body;
        body << std::ifstream(argv[1]).rdbuf();
        const auto steps = good(body.str());
        std::cout << steps.size() << " steps\n";
        for (const Day& d : days(steps, steps[0].at, 20))
            std::cout << d.year << '-' << d.month << '-' << d.day << ' ' << d.low << '/' << d.high << ' ' << d.rain
                      << " mm " << d.condition << '\n';
        return 0;
    }
    setenv("TZ", "UTC", 1);
    tzset();
    const std::string warm = R"("air_temperature":3.5,"wind_speed":4.1)";
    const std::string t12 = "2026-12-23T12:00:00Z", t13 = "2026-12-23T13:00:00Z", t14 = "2026-12-23T14:00:00Z";

    // Read.
    {
        const auto s = good(all(step(t12, warm, next(1, "lightrain", "0.2") + next(6, "rain", "9")) + "," +
                                step(t13, warm, next(6, "snow", "1.5")) + "," + step(t14, R"("air_temperature":-4)")));
        CHECK(s.size() == 3 && s[0].at == kNoon && s[1].at == kNoon + kHour);
        CHECK(s[0].celsius == 3.5 && s[0].wind == 4.1);
        CHECK(s[0].hours == 1 && s[0].symbol == "lightrain" && s[0].rain == 0.2);
        CHECK(s[1].hours == 6 && s[1].symbol == "snow" && s[1].rain == 1.5);
        CHECK(s[2].hours == 0 && s[2].symbol.empty() && !s[2].rain && !s[2].wind);  // absent, not zero
    }
    bad("", "no forecast");
    bad("<html>", "no forecast");
    bad("[]", "no forecast");
    bad("{}", "no forecast");
    bad(R"({"properties":{"timeseries":{}}})", "no forecast");
    bad(all(""), "no forecast");
    bad(std::string(kMaxBody + 1, ' '), "too long");
    bad(all(step(t12, warm) + "," + step(t13, "")), "step 2");
    bad(all(step(t12, R"("air_temperature":"3")")), "step 1");
    bad(all(step(t12, R"("air_temperature":400)")), "step 1");
    bad(all(step(t13, warm) + "," + step(t12, warm)), "step 2");
    bad(all(step(t12, warm) + "," + step(t12, warm)), "step 2");
    for (const char* time : {"2026-02-31T12:00:00Z", "2026-12-23T12:00:00", "2026-12-23T12:00:00+01:00", "yesterday",
                             "2026-12-23T12:00:00Zz", "2026-12-23T25:00:00Z", ""})
        bad(all(step(time, warm)), "step 1");
    bad(all("7"), "step 1");
    {
        std::string deep;
        for (int i = 0; i < 100000; ++i) deep += '[';
        bad(deep, "no forecast");
    }
    // A number that cannot be is left out; the step stays.
    CHECK(!good(all(step(t12, warm, next(1, "rain", "-1"))))[0].rain);
    {
        std::string many;
        for (int i = 0; i < 300; ++i) {
            char time[32];
            const std::time_t at = kNoon + i * kHour;
            std::strftime(time, sizeof time, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&at));
            many += (i ? "," : "") + step(time, warm);
        }
        CHECK(good(all(many)).size() == kMaxSteps);
    }

    // The words.
    CHECK(condition("clearsky_night") == "clear" && condition("fair_day") == "mostly clear");
    CHECK(condition("partlycloudy_polartwilight") == "partly cloudy" && condition("cloudy") == "cloudy");
    CHECK(condition("fog") == "fog");
    CHECK(condition("lightrainshowers_day") == "light rain" && condition("rain") == "rain");
    CHECK(condition("heavyrainshowers_day") == "heavy rain");
    CHECK(condition("heavyrainandthunder") == "thunderstorms" && condition("lightssleetshowersandthunder_day") == "thunderstorms");
    CHECK(condition("lightsnow") == "snow" && condition("heavysnow") == "heavy snow" && condition("heavysleet") == "sleet");
    CHECK(condition("").empty() && condition("plagueoffrogs").empty());

    // Now.
    const auto at = [](int64_t hours, double celsius, int covers, const char* symbol, double rain) {
        return Step{.at = kNoon + hours * kHour, .celsius = celsius, .wind = {}, .hours = covers, .symbol = symbol,
                    .rain = covers ? std::optional(rain) : std::nullopt};
    };
    {
        const std::vector<Step> s{at(0, 1, 1, "fog", 0), at(1, 2, 6, "fog", 0), at(7, 3, 6, "fog", 0)};
        CHECK(!current(s, kNoon - 1));
        CHECK(current(s, kNoon) == &s[0] && current(s, kNoon + kHour - 1) == &s[0]);
        CHECK(current(s, kNoon + kHour) == &s[1] && current(s, kNoon + 6 * kHour) == &s[1]);
        CHECK(current(s, kNoon + 13 * kHour - 1) == &s[2] && !current(s, kNoon + 13 * kHour));
        CHECK(!current({}, kNoon));
    }

    // The days. Six-hour steps count whole: 6 mm in six hours is 6 mm.
    {
        const std::vector<Step> s{at(-12, 9, 6, "snow", 50), at(-6, -9, 6, "snow", 50), at(0, 4, 6, "cloudy", 1),
                                  at(6, 2, 6, "rain", 6),    at(12, 0, 6, "rain", 0),    at(18, 1, 6, "rain", 0),
                                  at(24, 5, 6, "fog", 0),    at(30, 3, 6, "rain", 2),    at(36, 7, 0, "", 0)};
        const auto d = days(s, kNoon + 60, 7);
        CHECK(d.size() == 3);
        CHECK(d[0].year == 2026 && d[0].month == 12 && d[0].day == 23);
        CHECK(d[0].low == 2 && d[0].high == 4 && d[0].rain == 7);  // nothing of the morning that is over
        CHECK(d[0].condition == "cloudy");                         // noon's
        CHECK(d[1].day == 24 && d[1].low == 0 && d[1].high == 5 && d[1].rain == 2 && d[1].condition == "fog");
        CHECK(d[2].day == 25 && d[2].condition.empty());
        CHECK(days(s, kNoon, 2).size() == 2 && days(s, kNoon, 0).empty());
        // In the evening no noon is left: the most frequent, by hours.
        const std::vector<Step> e{at(4, 1, 1, "fog", 0), at(5, 1, 6, "rain", 0)};
        CHECK(days(e, kNoon + 4 * kHour, 7)[0].condition == "rain");
        // A step from before midnight that still holds is today's.
        const std::vector<Step> n{at(8, 1, 6, "rain", 1), at(14, 2, 6, "rain", 1)};
        const auto after = days(n, kNoon + 13 * kHour, 7);
        CHECK(after.size() == 1 && after[0].day == 24 && after[0].low == 1);
    }
    // The car's time zone says which day it is.
    {
        setenv("TZ", "NZST-12", 1);
        tzset();
        CHECK(days({at(0, 1, 1, "fog", 0)}, kNoon, 7)[0].day == 24);
        const auto m = moment(kNoon);
        CHECK(m.month == 12 && m.day == 24 && m.hour == 0 && m.minute == 0);
        setenv("TZ", "IST-5:30", 1);
        tzset();
        const auto half = moment(kNoon);
        CHECK(half.day == 23 && half.hour == 17 && half.minute == 30);
        setenv("TZ", "UTC", 1);
        tzset();
    }

    // Rain ahead.
    {
        const std::vector<Step> s{at(0, 1, 1, "rain", 5), at(1, 1, 1, "cloudy", 0), at(2, 1, 1, "cloudy", 0.05),
                                  at(3, 1, 1, "rain", 0.1), at(4, 1, 0, "", 0)};
        CHECK(nextWet(s, kNoon, 12) == &s[0]);  // it rains now
        CHECK(nextWet(s, kNoon + kHour, 12) == &s[3]);
        CHECK(!nextWet(s, kNoon + kHour, 2));
        CHECK(!nextWet(s, kNoon + 4 * kHour, 12));
    }
    std::puts("forecast: ok");
}
