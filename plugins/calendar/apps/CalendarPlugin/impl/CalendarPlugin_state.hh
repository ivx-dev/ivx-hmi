// The stand-in for Nina's node, for the tests (README.md).
#pragma once

#include "system/nina_calendar/nina_calendar.pb.h"

#include "Attach.h"

#include <cstdint>
#include <memory>
#include <string>

namespace system_nina_calendar {

struct CalendarPluginState {
    std::string start;
    uint64_t number = 0;
    std::string added;  // events, as JSON, each after a comma
    std::unique_ptr<ivx::plugin::Attach> core;
};

}  // namespace system_nina_calendar
