#pragma once

#include "lib/HvacPlugin_netgraph.hh"
#include "system/hvac/hvac.pb.h"

#include "Attach.h"
#include "Requests.h"

#include <memory>
#include <string>

namespace system_hvac {

struct HvacPluginState {
    ivx::vehicle::Requests requests;        // by "driver set" or "driver fan"; three seconds each: her within_ms is above it
    bool soon = false;                      // a timer runs for what is open
    std::unique_ptr<netgraph::CapabilityGatewayRef> gateway;
    std::string start;
    std::unique_ptr<netgraph::VehicleObserverRef> vehicle;
    system_hvac_HvacState now{};    // with its stamp
    std::string told;               // what it said, but for its stamp
    std::unique_ptr<ivx::plugin::Attach> core, nina;
};

}  // namespace system_hvac
