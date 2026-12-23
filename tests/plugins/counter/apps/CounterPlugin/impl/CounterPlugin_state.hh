#pragma once

#include "Attach.h"
#include "Settings.h"
#include "settings.hh"

#include <cstdint>
#include <memory>
#include <string>

namespace system_counter {

using CounterSettings = system_counter_CounterSettings;

struct CounterPluginState {
    std::string start;
    uint64_t revision = 1;
    uint32_t count = 0;
    std::unique_ptr<ivx::plugin::Settings<CounterSettings>> settings;
    std::unique_ptr<ivx::plugin::Attach> attach;
};

}  // namespace system_counter
