// The stand-in for Nina's node, for the tests (README.md).
#pragma once

#include "system/nina_narration/nina_narration.pb.h"

#include "Attach.h"

#include <cstdint>
#include <memory>
#include <string>
#include <thread>

namespace system_nina_narration {

struct NarrationPluginState {
    std::string start, file;  // the file has how many steps there are; without it 30
    uint32_t revision = 1;
    int steps = 30;
    std::unique_ptr<ivx::plugin::Attach> core;
    std::thread clock;  // her model asks for no timers, so its node has none
};

}  // namespace system_nina_narration
