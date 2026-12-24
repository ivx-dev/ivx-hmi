#pragma once

#include "system/test_air/test_air.pb.h"

#include "Attach.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>

namespace system_test_air {

struct TestAirPluginState {
    // A request that the car has not answered yet.
    struct Open {
        uint32_t number = 0;  // of the last one: the car's answer to an older one is nobody's
        int32_t wanted = 0;
    };
    std::string start;
    system_test_air_AirState now{};     // with its stamp
    std::array<std::array<Open, 2>, 3> open;  // by zone; its temperature, its fan
    system_test_air_AirPhase takes{};
    std::unique_ptr<ivx::plugin::Attach> core, nina;
};

}  // namespace system_test_air
