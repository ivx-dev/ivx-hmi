// A stand-in for the Vehicle Observer (README.md): it reads no vehicle and says so in every answer.
#include "lib/VehicleObserver.hh"

#include "TimerService.hh"
#include "system/services/sm/sm.pb.h"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string_view>

#ifndef THEIA_CODEC_system_services_sm_VehicleObserved
#define THEIA_CODEC_system_services_sm_VehicleObserved
THEIA_DECLARE_REMOTE_CODEC(system_services_sm_VehicleObserved)
#endif

namespace system_vehicle_observer {
namespace {

namespace rt = ::theia::runtime;

constexpr rt::TipcAddr StateManagement{0x8001001Du, 0u, "sm_gate"};  // Theia's system/services/sm

// The rest of the file's line that begins with `what`; "" when there is none.
std::string said(const std::string& what) {
    const char* path = std::getenv("IVX_VEHICLE_STANDIN");
    std::ifstream file(path ? path : "");
    for (std::string line; std::getline(file, line);)
        if (line.rfind(what + " ", 0) == 0) return line.substr(what.size() + 1);
    return "";
}

CarArea area() {
    CarArea m{};
    m.source = CAR_AREA_STAND_IN;
    const auto words = said("area");
    int latitude = 599, longitude = 108;  // Oslo
    std::istringstream in(words);
    if (!words.empty() && !(in >> latitude >> longitude && std::abs(latitude) <= 900 && std::abs(longitude) <= 1800)) return m;
    m.cell_count = 1;
    m.cell[0] = {latitude, longitude};
    return m;
}

}  // namespace

void VehicleObserver::init(VehicleObserverState&) {
    log().warn("STAND-IN: no vehicle is read here. The car's area and state are set by hand, for tests and the emulator");
    rt::post_info(*this, "tick");
}

void VehicleObserver::handle_info(const char* info, VehicleObserverState& s) {
    if (std::string_view(info) != "tick") return;
    const auto car = said("car");
    system_services_sm_VehicleObserved m{};
    if (car == "parked") m.state = system_services_sm_VehicleState_VehicleState_VEHICLE_PARKED;
    if (car == "ready") m.state = system_services_sm_VehicleState_VehicleState_VEHICLE_READY;
    if (car == "driving") m.state = system_services_sm_VehicleState_VehicleState_VEHICLE_DRIVING;
    const bool known = m.state != system_services_sm_VehicleState_VehicleState_VEHICLE_UNKNOWN;
    if (known) rt::cast(*this, m, StateManagement);  // and else silence, as of an observer that has lost its vehicle
    if (car != s.car) log().warn(("STAND-IN: the car is " + (known ? car : "in a state that nobody knows")).c_str());
    s.car = car;
    rt::process_timers().send_after(500, *this, "tick");
}

CarArea VehicleObserver::handle_call(const CarAreaGet&, VehicleObserverState& s) {
    const auto m = area();
    const auto now = m.cell_count ? std::to_string(m.cell[0].latitude_tenths) + " " + std::to_string(m.cell[0].longitude_tenths) : "not known";
    if (now != s.told) log().warn(("STAND-IN: the area in tenths of a degree: " + now).c_str());
    s.told = now;
    return m;
}

}  // namespace system_vehicle_observer
