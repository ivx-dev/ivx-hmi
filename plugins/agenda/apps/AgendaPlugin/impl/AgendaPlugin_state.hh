// The stand-in for Nina's node, for the tests (README.md).
#pragma once

#include "system/nina_agenda/nina_agenda.pb.h"

#include "Attach.h"

#include <cstdint>
#include <memory>
#include <string>
#include <thread>

namespace system_nina_agenda {

struct AgendaPluginState {
    std::string start, file, text;  // the file has what is coming; without it nothing is
    uint32_t revision = 1;
    uint64_t told = 0;  // the number of the last event for the page
    std::unique_ptr<ivx::plugin::Attach> core;
    std::thread clock;  // her model asks for no timers of Theia's, so its node has none
};

}  // namespace system_nina_agenda
