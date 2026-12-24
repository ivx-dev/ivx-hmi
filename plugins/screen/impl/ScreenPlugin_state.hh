#pragma once

#include "system/screen/screen.pb.h"

#include "Screen.h"

#include <functional>

namespace system_screen {
// All on the node's thread; //ivi-core/node has them.
struct ScreenPluginState {
    std::function<system_screen_ScreenState()> now;
    std::function<system_screen_ScreenAnswer(const ivx::Screen::Wish&)> ask;
};
}  // namespace system_screen
