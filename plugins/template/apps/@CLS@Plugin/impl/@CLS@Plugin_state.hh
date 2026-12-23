#pragma once

#include "Attach.h"
#include "Settings.h"
#include "settings.hh"

#include <cstdint>
#include <memory>
#include <string>

namespace system_@NAME@ {

using @CLS@Settings = system_@NAME@_@CLS@Settings;

struct @CLS@PluginState {
    std::string start;
    uint64_t revision = 1;
    uint32_t count = 0;
    std::unique_ptr<ivx::plugin::Settings<@CLS@Settings>> settings;
    std::unique_ptr<ivx::plugin::Attach> attach;
};

}  // namespace system_@NAME@
