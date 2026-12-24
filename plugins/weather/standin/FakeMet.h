// A stand-in for the weather service, on this machine, for tests and the emulator. No weather at all, but numbers: ten days from now on, each hour between 21 and 36 degrees, with a little rain.
#pragma once

#include "Server.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <string>

struct FakeMet {
    explicit FakeMet(int port = 0) : server([this](const std::string& request) { return answer(request); }, port) {}
    std::atomic<int> status{200};

    std::string env() const { return "http://" + server.host(); }
    std::string last() {  // the last request, whole
        const std::lock_guard lock(mutex_);
        return last_;
    }

private:
    static std::string stamp(std::time_t t, const char* form) {
        char out[40];
        std::tm utc{};
        std::strftime(out, sizeof out, form, gmtime_r(&t, &utc));
        return out;
    }
    // A day of it: 21 degrees now, 36 twelve hours on, 21 again; rain about the cool end, clouds with it.
    static std::string step(std::time_t hour, int i, int hours) {
        const double warm = (1 - std::cos(i * 3.14159265 / 12)) / 2;  // 0 to 1
        const double span = i < 48 ? 15 : 14 - i / 24 % 4 * 2.5;      // the days after the second are cooler, each its own
        const bool wet = warm < 0.3;
        const std::time_t at = hour + i * 3600;
        const bool day = at / 3600 % 24 >= 6 && at / 3600 % 24 < 18;
        const std::string symbol = wet ? "lightrain" : warm < 0.6 ? "cloudy" : std::string(warm < 0.8 ? "partlycloudy" : "clearsky") + (day ? "_day" : "_night");
        char out[900];
        std::snprintf(out, sizeof out, R"({"time":"%s","data":{"instant":{"details":{"air_temperature":%.2f,"dew_point_temperature":%.1f,"relative_humidity":%.0f,)"
                      R"("cloud_area_fraction":%.0f,"cloud_area_fraction_low":%.0f,"air_pressure_at_sea_level":%.1f,"wind_speed":%.1f,"wind_from_direction":%d}},)"
                      R"("next_%d_hours":{"summary":{"symbol_code":"%s"},"details":{"precipitation_amount":%.1f,"probability_of_precipitation":%.0f}}}})",
                      stamp(at, "%Y-%m-%dT%H:%M:%SZ").c_str(), 21 + span * warm, 14 + 3 * warm, 90 - 55 * warm, 100 - 95 * warm, 70 - 70 * warm,
                      1013 + 9 * std::sin(i / 30.0), 3.5 + 3 * warm, (200 + i * 3) % 360, hours, symbol.c_str(), wet ? 0.4 * hours : 0.0, wet ? 80 - 100 * warm : 5.0);
        return out;
    }
    std::string answer(const std::string& request) {
        {
            const std::lock_guard lock(mutex_);
            last_ = request;
        }
        if (status != 200) return ivx::net::reply(std::to_string(status) + " No", "", "");
        const std::time_t now = std::time(nullptr), hour = now - now % 3600;
        std::string steps;
        for (int i = 0; i < 48; ++i) steps += (i ? "," : "") + step(hour, i, 1);
        for (int i = 48; i < 48 + 32 * 6; i += 6) steps += "," + step(hour, i, 6);
        const char* http = "%a, %d %b %Y %H:%M:%S GMT";
        return ivx::net::reply("200 OK", "Date: " + stamp(now, http) + "\r\nExpires: " + stamp(now + 1800, http) + "\r\nLast-Modified: " +
                               stamp(now - 60, http) + "\r\n", R"({"type":"Feature","properties":{"timeseries":[)" + steps + "]}}");
    }
    std::mutex mutex_;
    std::string last_;

public:
    ivx::net::Server server;  // last: its thread ends before what it uses
};
