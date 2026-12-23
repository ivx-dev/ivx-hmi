// A stand-in for the weather service, on this machine, for tests and the emulator. No weather at all, but numbers: hours from now on, each a degree warmer than the last up to 36, with rain.
#pragma once

#include "Server.h"

#include <algorithm>
#include <atomic>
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
    std::string answer(const std::string& request) {
        {
            const std::lock_guard lock(mutex_);
            last_ = request;
        }
        if (status != 200) return ivx::net::reply(std::to_string(status) + " No", "", "");
        const std::time_t now = std::time(nullptr), hour = now - now % 3600;
        std::string steps;
        for (int i = 0; i < 48; ++i)
            steps += (i ? "," : "") + std::string(R"({"time":")") + stamp(hour + i * 3600, "%Y-%m-%dT%H:%M:%SZ") +
                     R"(","data":{"instant":{"details":{"air_temperature":)" + std::to_string(21 + std::min(i, 15)) +
                     R"(,"wind_speed":3.5}},"next_1_hours":{"summary":{"symbol_code":"lightrain"},"details":{"precipitation_amount":0.4}}}})";
        const char* http = "%a, %d %b %Y %H:%M:%S GMT";
        return ivx::net::reply("200 OK", "Date: " + stamp(now, http) + "\r\nExpires: " + stamp(now + 1800, http) + "\r\nLast-Modified: " +
                               stamp(now - 60, http) + "\r\n", R"({"type":"Feature","properties":{"timeseries":[)" + steps + "]}}");
    }
    std::mutex mutex_;
    std::string last_;

public:
    ivx::net::Server server;  // last: its thread ends before what it uses
};
