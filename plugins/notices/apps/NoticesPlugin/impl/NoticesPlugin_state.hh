#pragma once

#include "Attach.h"
#include "lib/notices_codecs.hh"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace system_notices {

using Clock = std::chrono::steady_clock;

struct Held {
    system_notices_Notice notice;
    Clock::time_point until;  // its expiry, by this process's clock
    uint64_t order;           // of publishing: of two as urgent, the older first
};

struct NoticesPluginState {
    std::string start;
    uint64_t revision = 1;
    std::string profile = "default";  // who chooses it is not decided (package.art)
    std::vector<Held> held;           // of every profile
    uint64_t order = 0;
    std::optional<Clock::time_point> armed;  // the timer set for the next expiry
    std::unique_ptr<ivx::plugin::Attach> attach;
};

}  // namespace system_notices
