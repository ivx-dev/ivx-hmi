// A stand-in for the Vehicle Observer (README.md): it reads no vehicle and says so in every answer.
#include "lib/VehicleObserver.hh"

#include "TimerService.hh"
#include "system/services/sm/sm.pb.h"

#ifdef IVX_VEHICLE_BROKER
#include "Broker.h"
#include "Seats.h"
#endif

#include <cstdlib>
#include <ctime>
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

// Lines "seat POSITION taken" or "empty"; a seat with another word or no line is not known.
CabinSeats seats(VehicleObserverState& s) {
    CabinSeats m{};
    m.source = CAR_AREA_STAND_IN;
    for (const std::string position : {"driver_seat", "front_seat", "rear_seat"}) {
        auto& seat = m.seat[m.seat_count++];
        seat.position[position.copy(seat.position, sizeof seat.position - 1)] = '\0';
        const auto word = said("seat " + position);
        seat.occupancy = word == "taken" ? SEAT_TAKEN : word == "empty" ? SEAT_EMPTY : SEAT_NOT_KNOWN;
        if (seat.occupancy != SEAT_TAKEN) s.stays.erase(position);
        else if (seat.stay = s.stays[position]; !seat.stay) seat.stay = s.stays[position] = ++s.stay;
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

#ifdef IVX_VEHICLE_BROKER
// The emulator's vehicle, of its Databroker: whoever shows it says that it is simulated.
CabinSeats simulatedSeats(const ivx::vehicle::Broker& broker) {
    CabinSeats m{};
    m.source = CAR_AREA_SIMULATED;
    const auto now = broker.now();
    for (size_t i = 0; i < now.size(); ++i) {
        const auto name = ivx::vehicle::seats()[i].name;
        auto& seat = m.seat[m.seat_count++];
        seat.position[name.copy(seat.position, sizeof seat.position - 1)] = '\0';
        seat.occupancy = !now[i] ? SEAT_NOT_KNOWN : now[i]->stay ? SEAT_TAKEN : SEAT_EMPTY;
        if (now[i]) seat.stay = now[i]->stay;
    }
    return m;
}
ivx::vehicle::Broker* theBroker = nullptr;  // as long as the process
#endif

}  // namespace

void VehicleObserver::init(VehicleObserverState& s) {
    timespec up{};
    clock_gettime(CLOCK_BOOTTIME, &up);  // above all that one before us has given
    s.stay = uint64_t(up.tv_sec) * 1000 + uint64_t(up.tv_nsec) / 1000000;
#ifdef IVX_VEHICLE_BROKER
    const auto set = [](const char* name) { const char* value = std::getenv(name); return std::string(value ? value : ""); };
    if (const auto address = set("IVX_VEHICLE_BROKER"); !address.empty())
        theBroker = new ivx::vehicle::Broker(
            ivx::vehicle::Broker::To{address, set("IVX_VEHICLE_BROKER_CA"), set("IVX_VEHICLE_BROKER_NAME"), set("IVX_VEHICLE_BROKER_TOKEN"), ""},
            ivx::vehicle::seatRows(),
            [this](const std::string& words) { log().info(words.c_str()); });
#endif
    log().warn("STAND-IN: no vehicle is read here. The car's area, state and seats are set by hand, for tests and the emulator");
    rt::post_info(*this, "tick");
}

void VehicleObserver::handle_info(const char* info, VehicleObserverState& s) {
    if (std::string_view(info) != "tick") return;
    seats(s);  // a change that nobody asks about in time is one too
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

CabinSeats VehicleObserver::handle_call(const CabinSeatsGet&, VehicleObserverState& s) {
#ifdef IVX_VEHICLE_BROKER
    if (theBroker) return simulatedSeats(*theBroker);
#endif
    return seats(s);
}

}  // namespace system_vehicle_observer
