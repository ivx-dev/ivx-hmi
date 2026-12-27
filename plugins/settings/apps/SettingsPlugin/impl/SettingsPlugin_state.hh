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
    // The car's software, as her answers from UCM would say it (/api/software); a test moves it (test_software).
    std::string step = "up_to_date", runs = "ivx-1.4.0", offered, reason, parked = "true", refuse, valid = "true";
    bool silent = false;  // UCM does not answer
    // Day and night (/api/appearance), as she keeps it in the profile: auto, light or dark. `appearanceMissing`: a Nina without it (404).
    std::string choice = "auto";
    bool appearanceMissing = false;
    std::unique_ptr<ivx::plugin::Attach> core;
};

}  // namespace system_nina_settings
