#pragma once

#include "lib/HvacPlugin_netgraph.hh"
#include "system/hvac/hvac.pb.h"

#include "Attach.h"

#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace system_hvac {

struct HvacPluginState {
    // The last request on one setting, by "driver set" or "driver fan".
    struct Request {
        uint32_t number = 0;                // of the last one: what became of an older one is nobody's
        float wanted = 0;
        std::vector<float> earlier;         // asked for just before it: the vehicle may still come by there
        bool taken = false;                 // by the vehicle's gateway
        std::chrono::steady_clock::time_point until;
        system_hvac_HvacPhase phase{};
    };
    std::map<std::string, Request> requests;
    uint32_t number = 0;
    bool soon = false;                      // a timer runs for what is open
    std::unique_ptr<netgraph::CapabilityGatewayRef> gateway;
    std::string start;
    std::unique_ptr<netgraph::VehicleObserverRef> vehicle;
    system_hvac_HvacState now{};    // with its stamp
    std::string told;               // what it said, but for its stamp
    std::unique_ptr<ivx::plugin::Attach> core, nina;
};

}  // namespace system_hvac
