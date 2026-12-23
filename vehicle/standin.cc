// A stand-in for the Vehicle Observer (README.md): it reads no vehicle and says so in every answer.
#include "lib/VehicleObserver.hh"

#include "TimerService.hh"
#include "system/services/sm/sm.pb.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>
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

// Lines "air ZONE MEASURED SET FAN", "-" for what is not known; "air none": nothing is. No more than the observer may
// read of a vehicle (s-e069938d models/vehicle/allowlist.yaml): measured is the cabin alone, the one fan is the driver's.
CabinAir air() {
    CabinAir m{};
    m.source = CAR_AREA_STAND_IN;
    const char* path = std::getenv("IVX_VEHICLE_STANDIN");
    std::ifstream file(path ? path : "");
    std::string lines;
    for (std::string line; std::getline(file, line);)
        if (line.rfind("air ", 0) == 0) lines += line.substr(4) + "\n";
    if (lines.empty()) lines = "cabin 22.5 - -\ndriver - 21.5 40\npassenger - 22 -\nrear - 23 -\n";
    std::istringstream in(lines);
    for (std::string line; std::getline(in, line) && m.zone_count < std::size(m.zone);) {
        std::string zone, celsius, set, fan;
        if (!(std::istringstream(line) >> zone >> celsius >> set >> fan)) continue;
        const bool seat = zone == "driver" || zone == "passenger" || zone == "rear";
        if (!seat && zone != "cabin") continue;
        auto& z = m.zone[m.zone_count++];
        z.zone[zone.copy(z.zone, sizeof z.zone - 1)] = '\0';
        const auto number = [](const std::string& word, float low, float high) -> std::optional<float> {
            char* end = nullptr;
            const float value = std::strtof(word.c_str(), &end);
            return *end || end == word.c_str() || !(value >= low && value <= high) ? std::nullopt : std::optional(value);
        };
        if (const auto v = number(celsius, -60, 100); v && !seat) z.celsius[z.celsius_count++] = *v;
        if (const auto v = number(set, 0, 50); v && seat) z.set_celsius[z.set_celsius_count++] = *v;
        if (const auto v = number(fan, 0, 100); v && zone == "driver") z.fan_percent[z.fan_percent_count++] = static_cast<uint32_t>(*v);
    }
    return m;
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
    log().warn("STAND-IN: no vehicle is read here. The car's area, state and air are set by hand, for tests and the emulator");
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

CabinAir VehicleObserver::handle_call(const CabinAirGet&, VehicleObserverState&) { return air(); }

}  // namespace system_vehicle_observer
