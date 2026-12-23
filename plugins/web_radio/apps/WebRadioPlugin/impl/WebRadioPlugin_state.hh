// State of WebRadioPlugin. WRITE-ONCE, yours.
#pragma once
#include <cstdint>

namespace system_web_radio {

struct WebRadioPluginState {
    uint32_t sent = 0;
};

}  // namespace system_web_radio
