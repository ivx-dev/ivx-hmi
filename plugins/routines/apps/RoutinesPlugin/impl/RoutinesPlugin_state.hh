// The stand-in for Nina's node, for the tests (README.md).
#pragma once

#include "system/nina_routines/nina_routines.pb.h"

#include "Attach.h"

#include <cstdint>
#include <memory>
#include <string>
#include <thread>

namespace system_nina_routines {

struct RoutinesPluginState {
    std::string start, file, text;  // the file has the routines, a line each; without it there are none
    uint32_t revision = 1;
    std::unique_ptr<ivx::plugin::Attach> core;
    std::thread clock;  // her model asks for no timers of Theia's, so its node has none
};

}  // namespace system_nina_routines
