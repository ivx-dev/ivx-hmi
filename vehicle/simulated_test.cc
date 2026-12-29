// The stand-in told where the Databroker is: simulated_test DATABROKER TESTDATA VEHICLE-STANDIN
#include "Databroker.h"
#include "NodeRef.hh"
#include "TipcMux.hh"
#include "lib/VehicleObserver.hh"

#include <thread>

namespace rt = ::theia::runtime;
using namespace system_vehicle_observer;

static int standin = 0;
static test::Databroker* databroker = nullptr;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); if (standin > 0) kill(standin, SIGKILL); databroker->end(SIGKILL); std::_Exit(1); } } while (false)

struct Observer { static constexpr const char* kNodeName = "vehicle_observer"; };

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
int main(int, char** argv) {
    test::Databroker itself{argv[1], argv[2]};
    databroker = &itself;
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    mux.start();
    const std::string file = itself.folder + "/car";
    std::ofstream(file) << "area 485 23\nseat driver_seat taken\n";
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
    const std::string nobody = "simulated|driver_seat ?|front_seat ?|rear_seat ?";
    start();
    CHECK(seated(nobody, nullptr, [] {}));  // before there is a Databroker, and not what the file says
    itself.start();
    CHECK(itself.up());
    test::Provider provider(itself);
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
    CHECK(seated(nobody, nullptr, [] {}));
    std::puts("PASS without the Databroker no seat is known, and nothing of the file");
    kill(standin, SIGKILL);
    waitpid(standin, nullptr, 0);
    unlink(file.c_str());
    std::fflush(stdout);
    return 0;
}
