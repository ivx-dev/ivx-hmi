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
    std::string spans = "[]", look, weights = "\"weights\":[0.45,0.45,0.1],\"min_stay\":\"1h30m\",\"advantage\":0.06";
    // Who is here, and what was chosen for them, as the page asks it: "NAME VALUE".
    std::string person = "nina", voice, hold, attire;
    std::string bubble = "1.5", points = "[]";
    bool wake = true, noise = false;
    std::string asked;     // what was asked of her, one after the other (test_asked)
    std::string lacks;     // an action she does not take (test_does)
    // The car's software, as her answers from UCM would say it (/api/software); a test moves it (test_software).
    std::string step = "up_to_date", runs = "ivx-1.4.0", offered, reason, parked = "true", refuse, valid = "true";
    bool silent = false;  // UCM does not answer
    // Day and night (/api/appearance), as she keeps it in the profile: auto, light or dark. `appearanceMissing`: a Nina without it (404).
    std::string choice = "auto";
    bool appearanceMissing = false;
    std::unique_ptr<ivx::plugin::Attach> core;
};

}  // namespace system_nina_settings
