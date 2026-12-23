#pragma once

#include <string>

namespace system_vehicle_observer {

struct VehicleObserverState {
    std::string told, car;  // what the log has of the place, and of the car's state
};

}  // namespace system_vehicle_observer
