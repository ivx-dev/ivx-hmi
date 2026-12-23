// What the weather's node holds. The weather itself is //forecast, which knows no Theia.
#pragma once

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
    std::string told;            // what the last state said, but for its stamp
    std::unique_ptr<ivx::plugin::Attach> core, nina;
};

}  // namespace system_weather
