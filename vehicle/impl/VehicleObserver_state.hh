#pragma once

#include <cstdint>
#include <map>
#include <string>

namespace system_vehicle_observer {

struct VehicleObserverState {
    std::string told, car;  // what the log has of the place, and of the car's state
    std::map<std::string, uint64_t> stays;  // the seats that the file says are taken
    uint64_t stay = 0;                      // the last number given
};

}  // namespace system_vehicle_observer
