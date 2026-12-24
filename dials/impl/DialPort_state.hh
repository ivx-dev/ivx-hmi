#pragma once

#include "system/dials/dials.pb.h"

#include <functional>

namespace system_dials {
struct DialPortState {
    std::function<void(system_dials_DialMove)> moved;  // on the node's thread
};
}  // namespace system_dials
