#pragma once

#include "system/dials/dials.pb.h"

#include <functional>

namespace system_dials {
// All on the node's thread.
struct DialPortState {
    std::function<void(const system_dials_DialMoved&)> moved;
    std::function<void(const system_dials_DialsThere&)> there;
    std::function<void()> due;  // post_info: there is something to say to the reader
};
}  // namespace system_dials
