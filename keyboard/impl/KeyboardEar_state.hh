#pragma once

#include "system/nina_page/nina_page.pb.h"

#include <functional>

namespace system_keyboard {
struct KeyboardEarState {
    std::function<void(const system_nina_page_PageEvent&)> heard;  // on the node's thread
};
}  // namespace system_keyboard
