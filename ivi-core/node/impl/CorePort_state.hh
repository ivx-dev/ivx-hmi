#pragma once

#include <cstdint>
#include <functional>

namespace system_ivi_core {
struct CorePortState {
    // True: a plugin of this id and name is installed. The start is taken note of, and why Nina does not
    // take it (empty: she does, or has not said).
    std::function<bool(uint32_t id, const char* name, const char* start, const char* nina)> attach;
};
}  // namespace system_ivi_core
