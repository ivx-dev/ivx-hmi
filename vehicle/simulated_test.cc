// The stand-in told where the Databroker is: simulated_test DATABROKER TESTDATA VEHICLE-STANDIN
#include "Databroker.h"
#include "NodeRef.hh"
#include "TipcMux.hh"
#include "lib/CapabilityGateway.hh"
#include "lib/VehicleObserver.hh"

#include <thread>

namespace rt = ::theia::runtime;
using namespace system_vehicle_observer;

static int standin = 0;
static test::Databroker* databroker = nullptr;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); if (standin > 0) kill(standin, SIGKILL); databroker->end(SIGKILL); std::_Exit(1); } } while (false)

struct Observer { static constexpr const char* kNodeName = "vehicle_observer"; };

struct Gateway { static constexpr const char* kNodeName = "capability_gateway"; };
static int asks(const char* zone, float celsius, int fan = -1) {  // the answer; -1: none
    rt::RemoteRef<Gateway, 0xD0495202u, 0u> gateway;
    CabinAirSet m{};
    std::snprintf(m.zone, sizeof m.zone, "%s", zone);
    if (fan < 0) m.set_celsius[m.set_celsius_count++] = celsius;
    else m.fan_percent[m.fan_percent_count++] = uint32_t(fan);
    if (!gateway.connect(500)) return -1;
    const auto r = rt::call<CabinAirAnswer>(gateway, m, 0, 1000);
    return r.tag == rt::CallTag::Reply ? int(r.reply.taken) : -1;
}
static std::string can() {  // as "driver 11|passenger 10|": the temperature, the fan
    rt::RemoteRef<Gateway, 0xD0495202u, 0u> gateway;
    if (!gateway.connect(500)) return "nobody";
    const auto r = rt::call<CabinAirCans>(gateway, CabinAirCansGet{}, 0, 1000);
    std::string out = r.tag == rt::CallTag::Reply ? "" : "no answer";
    for (size_t i = 0; i < r.reply.zone_count; ++i) out += std::string(r.reply.zone[i].zone) + (r.reply.zone[i].celsius ? " 1" : " 0") + (r.reply.zone[i].fan ? "1|" : "0|");
    return out;
}
static std::string said() {  // as "simulated|cabin 21.5 - -|driver - 22 0"
    rt::RemoteRef<Observer, 0xD0495201u, 0u> observer;
    if (!observer.connect(500)) return "nobody";
    const auto r = rt::call<CabinAir>(observer, CabinAirGet{}, 0, 500);
    if (r.tag != rt::CallTag::Reply) return "no answer";
    std::string out = r.reply.source == system_vehicle_observer_CarAreaSource_CarAreaSource_CAR_AREA_SIMULATED ? "simulated" : "another source";
    for (size_t i = 0; i < r.reply.zone_count; ++i) {
        const auto& z = r.reply.zone[i];
        char words[80];
        const auto number = [](size_t known, float v) { char n[16]; std::snprintf(n, sizeof n, "%g", double(v)); return std::string(known ? n : "-"); };
        std::snprintf(words, sizeof words, "|%s %s %s %s", z.zone, number(z.celsius_count, z.celsius[0]).c_str(),
                      number(z.set_celsius_count, z.set_celsius[0]).c_str(), number(z.fan_percent_count, float(z.fan_percent[0])).c_str());
        out += words;
    }
    return out;
}
static std::string seats(uint64_t* stay = nullptr) {  // as "simulated|driver_seat taken|front_seat ?|rear_seat ?"
    rt::RemoteRef<Observer, 0xD0495201u, 0u> observer;
    if (!observer.connect(500)) return "nobody";
    const auto r = rt::call<CabinSeats>(observer, CabinSeatsGet{}, 0, 500);
    if (r.tag != rt::CallTag::Reply) return "no answer";
    std::string out = r.reply.source == CAR_AREA_SIMULATED ? "simulated" : r.reply.source == CAR_AREA_STAND_IN ? "stand-in" : "another source";
    for (size_t i = 0; i < r.reply.seat_count; ++i) {
        const auto& s = r.reply.seat[i];
        out += std::string("|") + s.position + (s.occupancy == SEAT_TAKEN ? " taken" : s.occupancy == SEAT_EMPTY ? " empty" : " ?");
        if ((s.occupancy == SEAT_TAKEN) != (s.stay != 0)) out += " and a wrong stay";
        if (!i && stay) *stay = s.stay;
    }
    return out;
}
static bool seated(const std::string& wanted, uint64_t* stay, auto meanwhile) {
    std::string last;
    for (int i = 0; i < 100; ++i) {
        meanwhile();
        if ((last = seats(stay)) == wanted) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    std::fprintf(stderr, "the seats: %s\n", last.c_str());
    return false;
}
static bool says(const std::string& wanted, int ms = 5000) {
    std::string last;
    for (const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms); std::chrono::steady_clock::now() < until;) {
        if ((last = said()) == wanted) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    std::fprintf(stderr, "it says %s\n", last.c_str());
    return false;
}

int main(int, char** argv) {
    test::Databroker itself{argv[1], argv[2]};
    databroker = &itself;
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    mux.start();
    const std::string file = itself.folder + "/car";
    std::ofstream(file) << "air cabin 30 - -\narea 485 23\nseat driver_seat taken\n";
    setenv("IVX_VEHICLE_STANDIN", file.c_str(), 1);
    setenv("IVX_VEHICLE_BROKER", itself.address().c_str(), 1);
    setenv("IVX_VEHICLE_BROKER_TOKEN", (itself.data + "/reader.token").c_str(), 1);
    const auto start = [&] {  // the stand-in, with what is set in the environment now
        standin = fork();
        if (!standin) {
            execl(argv[3], argv[3], nullptr);
            std::_Exit(127);
        }
    };
    start();  // first with no simulator chosen: no grant to carry anything out (INF-T13's first run)
    CHECK(says("simulated"));  // before there is a Databroker, and not what the file says
    itself.start();
    test::Provider provider(itself);
    const std::string cabin = "AmbientAirTemperature", driver = "Station.Row1.Driver.Temperature", passenger = "Station.Row1.Passenger.Temperature";
    const auto all = [&] { return provider.number(cabin, 21.5f) && provider.number(driver, 22) && provider.number(passenger, 20.5f) && provider.fan(40); };
    bool right = false;
    for (int i = 0; i < 50 && !right; ++i) {
        CHECK(all());
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        right = said() == "simulated|cabin 21.5 - -|driver - 22 40|passenger - 20.5 -";
    }
    CHECK(right);
    std::puts("PASS the emulator's vehicle: each zone once, with what is measured, set and the fan, and that it is simulated");

    // INF-T13 (IVX-INF 4.5): "A live climate.setTemperature request reaching VehicleCapability returns UNAVAILABLE_READ_ONLY or
    // DENIED with zero outbound writes. ... Never redirect a denied action to simulation. An explicitly selected simulator uses
    // separate identity, endpoint, credentials and visible provenance. A simulated setpoint acknowledgement cannot confirm a
    // measured cabin temperature." The first run: nothing chosen to carry out a setting (no actuation grant): every request is
    // refused as read only, nothing reaches the vehicle, nothing is changed, the file's stand-in does not take it over.
    const std::string before = "simulated|cabin 21.5 - -|driver - 22 40|passenger - 20.5 -";
    {
        test::Carrier vehicle(provider);
        CHECK(vehicle.ready && all());
        const int answers[] = {asks("driver", 23), asks("driver", 0, 70), asks("passenger", 19), asks("cabin", 20), asks("rear", 20)};
        std::this_thread::sleep_for(std::chrono::milliseconds(600));  // twice the time the vehicle needs to report it
        CHECK(vehicle.actuated == 0);  // first: whatever was answered, nothing was sent
        for (const int one : answers) CHECK(one == CABIN_AIR_READ_ONLY);
        CHECK(said() == before && can() == "");
    }
    std::puts("PASS INF-T13 run 1: without a chosen simulator every setting is refused as read only, zero writes reach the vehicle, nothing changes");
    kill(standin, SIGKILL);
    waitpid(standin, nullptr, 0);
    setenv("IVX_VEHICLE_BROKER_ACTUATE", (itself.data + "/actuate.token").c_str(), 1);  // the simulator, chosen by its own credential
    start();
    right = false;
    for (int i = 0; i < 50 && !right; ++i) {  // it reads what is published after it subscribes
        CHECK(all());
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        right = said() == before;
    }
    CHECK(right);
    CHECK(can() == "driver 11|passenger 10|");
    CHECK(asks("driver", 23) == CABIN_AIR_UNAVAILABLE);
    {
        test::Carrier vehicle(provider);
        CHECK(vehicle.ready && all() && asks("driver", 23.5f) == CABIN_AIR_TAKEN && asks("driver", 0, 70) == CABIN_AIR_TAKEN);
        CHECK(asks("passenger", 19) == CABIN_AIR_TAKEN && says("simulated|cabin 21.5 - -|driver - 23.5 70|passenger - 19 -", 2000));
        CHECK(asks("rear", 20) == CABIN_AIR_READ_ONLY && asks("passenger", 0, 30) == CABIN_AIR_READ_ONLY && asks("cabin", 20) == CABIN_AIR_READ_ONLY);
        CHECK(vehicle.actuated == 3);  // the three taken, none of the refused
        // Its acknowledgement is of the setpoint it was asked for, labelled simulated; the measured cabin is not touched by it.
        CHECK(says("simulated|cabin 21.5 - -|driver - 23.5 70|passenger - 19 -", 1000));
    }
    std::puts("PASS the way back: what is asked for is what the vehicle then reports, and only its three settings");
    std::puts("PASS INF-T13 run 2: the chosen simulator carries out its three settings, labelled simulated; the measured cabin stays its own");
    uint64_t first = 0, second = 0, third = 0;
    const std::string driver_in = "simulated|driver_seat taken|front_seat empty|rear_seat ?";
    const auto sit = [&](const char* who) { return [&, who] { CHECK(provider.seat("Row1.DriverSide", who) && provider.seat("Row1.PassengerSide", "EMPTY")); }; };
    CHECK(seated(driver_in, &first, sit("OCCUPIED")));
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    CHECK(seated(driver_in, &second, sit("OCCUPIED")) && second == first);
    CHECK(seated("simulated|driver_seat ?|front_seat empty|rear_seat ?", nullptr, sit("UNKNOWN")));
    CHECK(seated(driver_in, &second, sit("OCCUPIED")) && second > first);
    // Nobody asks between the two. The Databroker drops what is overtaken before a slow machine has read it: a longer gap then,
    // but under the three seconds after which a seat is not known, which would be a new stay by itself.
    for (int gap = 100; third <= second && gap <= 1600; gap *= 2) {
        sit("EMPTY")();
        std::this_thread::sleep_for(std::chrono::milliseconds(gap));
        sit("OCCUPIED")();
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        CHECK(seated(driver_in, &third, [] {}));
    }
    CHECK(third > second);
    std::puts("PASS the seats: taken, empty or not known, and another stay after each gap");
    itself.end(SIGKILL);
    CHECK(asks("driver", 23) == CABIN_AIR_UNAVAILABLE);
    CHECK(says("simulated", 1000) && seats() == "simulated|driver_seat ?|front_seat ?|rear_seat ?");
    std::puts("PASS without the Databroker no number, and nothing of the file");
    kill(standin, SIGKILL);
    waitpid(standin, nullptr, 0);
    unlink(file.c_str());
    std::fflush(stdout);
    return 0;
}
