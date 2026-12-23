#pragma once
#include "lib/WeatherView_netgraph.hh"
#include "system/weather/weather.pb.h"

#include "View.h"

namespace system_weather {

struct WeatherInView {
    using Ref = netgraph::WeatherPluginRef;
    using State = system_weather_WeatherState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct WeatherViewState {
    ivx::View<WeatherInView> view;
};

}  // namespace system_weather
