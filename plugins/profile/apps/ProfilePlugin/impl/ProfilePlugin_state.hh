#pragma once

#include "Attach.h"
#include "lib/profile_codecs.hh"

#include <cstdint>
#include <memory>
#include <string>

namespace system_profile {

struct ProfilePluginState {
    std::string start;
    std::string profile;  // the account's at every start (package.art)
    uint64_t epoch = 0;   // kept in the folder `state` before it is told: never the same twice
    std::unique_ptr<ivx::plugin::Attach> attach;
};

}  // namespace system_profile
