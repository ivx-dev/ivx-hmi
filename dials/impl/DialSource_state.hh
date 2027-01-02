#pragma once

#include "system/dials/dials.pb.h"

#include <functional>

namespace system_dials {
struct DialSourceState {
    std::function<void(const system_dials_DialsShown&)> shown;  // on the node's thread; none: this source has no screens
};
}  // namespace system_dials
