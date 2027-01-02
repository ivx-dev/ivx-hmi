// The presenter's node state. Apache-2.0.
#pragma once

#include "Attach.h"
#include "impl/Wifi.hh"

#include <cstdint>
#include <memory>
#include <string>

namespace system_wifi {

struct WifiPluginState {
    std::string start;
    uint64_t revision = 1;
    std::unique_ptr<ivx::plugin::Attach> attach;
    std::unique_ptr<::wifi::Wifi> wifi;  // its thread posts to the node: gone first
};

}  // namespace system_wifi
