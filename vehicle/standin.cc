// A stand-in for the Vehicle Observer (README.md): it reads no vehicle and says so in every answer.
#include "lib/VehicleObserver.hh"

#include <cstdlib>
#include <fstream>

namespace system_vehicle_observer {
namespace {

// Oslo, or what the file says: "LATITUDE LONGITUDE" in tenths of a degree, "none" for not known.
CarArea area() {
    CarArea m{};
    m.source = CAR_AREA_STAND_IN;
    m.cell_count = 1;
    m.cell[0] = {599, 108};
    const char* path = std::getenv("IVX_VEHICLE_STANDIN");
    std::ifstream file(path ? path : "");
    if (!file) return m;
    int latitude = 0, longitude = 0;
    if (file >> latitude >> longitude && std::abs(latitude) <= 900 && std::abs(longitude) <= 1800)
        m.cell[0] = {latitude, longitude};
    else
        m = {m.source, 0, {}, 0};
    return m;
}

}  // namespace

void VehicleObserver::init(VehicleObserverState&) {
    log().warn("STAND-IN: no vehicle is read here. The car's area is a fixed one, for tests and the emulator");
}

void VehicleObserver::handle_info(const char*, VehicleObserverState&) {}

CarArea VehicleObserver::handle_call(const CarAreaGet&, VehicleObserverState& s) {
    const auto m = area();
    const auto now = m.cell_count ? std::to_string(m.cell[0].latitude_tenths) + " " + std::to_string(m.cell[0].longitude_tenths) : "not known";
    if (now != s.told) log().warn(("STAND-IN: the area in tenths of a degree: " + now).c_str());
    s.told = now;
    return m;
}

}  // namespace system_vehicle_observer
