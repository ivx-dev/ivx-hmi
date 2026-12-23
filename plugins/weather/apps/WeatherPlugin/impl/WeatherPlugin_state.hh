// What the weather's node holds. The weather itself is //forecast, which knows no Theia.
#pragma once

#include "lib/WeatherPlugin_netgraph.hh"

#include "Attach.h"
#include "Settings.h"
#include "net/Get.h"
#include "settings.hh"
#include "Source.h"

#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

namespace system_weather {

using WeatherSettings = system_weather_WeatherSettings;

struct WeatherPluginState {
    std::string start;
    uint64_t revision = 1;
    std::unique_ptr<ivx::plugin::Settings<WeatherSettings>> settings;
    ivx::weather::Source source;
    std::unique_ptr<netgraph::VehicleObserverRef> vehicle;
    int64_t askPlace = 0;        // not before
    bool standIn = false;        // the place
    bool invented = false;       // the forecast
    std::string told;            // what the last state said, but for its stamp
    std::unique_ptr<ivx::plugin::Attach> core, nina;

    // What the service says, from the reader's thread to the node's.
    std::string from;            // "https://api.met.no", or a test's own server
    std::mutex mutex;
    std::deque<std::pair<uint64_t, ivx::net::Answer>> came;
    std::unique_ptr<ivx::net::Get> get;  // none: nobody may be asked. Last: its thread ends before what it writes to
};

}  // namespace system_weather
