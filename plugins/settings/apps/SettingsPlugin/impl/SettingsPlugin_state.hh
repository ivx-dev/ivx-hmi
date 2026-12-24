// The stand-in for Nina's node, for the tests (README.md).
#pragma once

#include "system/nina_settings/nina_settings.pb.h"

#include "Attach.h"

#include <cstdint>
#include <memory>
#include <string>

namespace system_nina_settings {

struct SettingsPluginState {
    std::string start;
    uint64_t number = 0;
    bool quiet = false, greet = false;  // do not disturb, her greeting
    std::unique_ptr<ivx::plugin::Attach> core;
};

}  // namespace system_nina_settings
