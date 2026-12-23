// What the weather's node holds. The weather itself is //forecast, which knows no Theia.
#pragma once

#include "lib/WeatherPlugin_netgraph.hh"

#include "Attach.h"
#include "Source.h"

#include <cstdint>
#include <memory>
#include <string>

namespace system_weather {

struct WeatherPluginState {
    std::string start;
    uint64_t revision = 1;
    bool sendArea = false;       // after a start always no, until settings are kept (README.md)
    ivx::weather::Source source;
    std::unique_ptr<netgraph::VehicleObserverRef> vehicle;
    int64_t askPlace = 0;        // not before
    bool standIn = false;
    std::string told;            // what the last state said, but for its stamp
    std::unique_ptr<ivx::plugin::Attach> core, nina;
};

}  // namespace system_weather
