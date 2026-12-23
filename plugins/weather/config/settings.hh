// Made by plugins/generate from system/weather/package.art.
// keys: send_area
#pragma once

#include "SettingsFields.h"
#include "system/weather/weather.pb.h"

namespace ivx::plugin {

template <> struct SettingsOf<system_weather_WeatherSettings> {
    template <class M, class F> static void each(M& m, F&& f) {
        f("send_area", m.send_area, Toggle{false});
    }
};

}  // namespace ivx::plugin
