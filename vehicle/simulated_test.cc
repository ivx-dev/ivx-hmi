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
    std::ofstream(file) << "air cabin 30 - -\narea 485 23\n";
    setenv("IVX_VEHICLE_STANDIN", file.c_str(), 1);
    setenv("IVX_VEHICLE_BROKER", itself.address().c_str(), 1);
    setenv("IVX_VEHICLE_BROKER_TOKEN", (itself.data + "/reader.token").c_str(), 1);
    standin = fork();
    if (!standin) {
        execl(argv[3], argv[3], nullptr);
        std::_Exit(127);
    }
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
    itself.end(SIGKILL);
    CHECK(says("simulated", 1000));
    std::puts("PASS without the Databroker no number, and nothing of the file");
    kill(standin, SIGKILL);
    waitpid(standin, nullptr, 0);
    unlink(file.c_str());
    std::fflush(stdout);
    return 0;
}
