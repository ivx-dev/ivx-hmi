#pragma once

#include "lib/HvacPlugin_netgraph.hh"
#include "system/hvac/hvac.pb.h"

#include "Attach.h"
#include "Broker.h"
#include "Requests.h"

#include <memory>
#include <string>

namespace system_hvac {

struct HvacPluginState {
    ivx::vehicle::Requests requests;        // by "driver set" or "driver fan"; three seconds each: her within_ms is above it
    bool soon = false;                      // a timer runs for what is open
    std::string start;
    std::unique_ptr<ivx::vehicle::Broker> vehicle;  // our own connection; none: no address was given
    bool real = false;              // the image says so: else what is read is a simulated vehicle's
    system_hvac_HvacState now{};    // with its stamp
    std::string told;               // what it said, but for its stamp
    std::unique_ptr<ivx::plugin::Attach> core, nina;
};

}  // namespace system_hvac
