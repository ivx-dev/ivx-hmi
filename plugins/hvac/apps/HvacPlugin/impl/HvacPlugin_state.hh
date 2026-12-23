#pragma once

#include "lib/HvacPlugin_netgraph.hh"
#include "system/hvac/hvac.pb.h"

#include "Attach.h"

#include <cstdint>
#include <memory>
#include <string>

namespace system_hvac {

struct HvacPluginState {
    std::string start;
    std::unique_ptr<netgraph::VehicleObserverRef> vehicle;
    system_hvac_HvacState now{};    // with its stamp
    std::string told;               // what it said, but for its stamp
    std::unique_ptr<ivx::plugin::Attach> core, nina;
};

}  // namespace system_hvac
