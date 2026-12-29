// The stand-in with Theia's real State Management: what the file says is the car's state there, and IVI Core reads it.
//   standin_test SM VEHICLE-STANDIN
#include "CarWatch.h"
#include "NodeRef.hh"
#include "TipcMux.hh"
#include "lib/VehicleObserver.hh"
#include "system/services/sm/sm.pb.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace rt = ::theia::runtime;
#define CODEC(T) THEIA_DECLARE_REMOTE_CODEC(system_services_sm_##T)
CODEC(SystemBoot)
CODEC(StartupComplete)
CODEC(SmEmpty)
CODEC(SmStateMsg)

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::_Exit(1); } } while (false)

struct Sm { static constexpr const char* kNodeName = "sm_daemon"; };
struct Test { static constexpr const char* kNodeName = "standin_test"; } test;

static int start(const char* program) {
    const int pid = fork();
    if (!pid) {
        execl(program, program, nullptr);
        std::_Exit(127);
    }
    return pid;
}

static int state() {  // -1: no answer
    rt::RemoteRef<Sm, 0x8001000Du, 0u> sm;
    if (!sm.connect(1000)) return -1;
    const auto r = rt::call<system_services_sm_SmStateMsg>(sm, system_services_sm_SmEmpty{}, 0, 1000);
    return r.tag == rt::CallTag::Reply ? int(r.reply.state) : -1;
}
static bool becomes(int wanted, int ms) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (std::chrono::steady_clock::now() < until) {
        if (state() == wanted) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    std::fprintf(stderr, "it is %d, not %d\n", state(), wanted);
    return false;
}

// State Management is there. Its start is no measurement: only its end, or a limit for what never comes, stops the wait.
static bool up(int pid) {
    const auto ended = [&] {
        siginfo_t how{};
        return waitid(P_PID, id_t(pid), &how, WEXITED | WNOHANG | WNOWAIT) != 0 || how.si_pid == pid;
    };
    for (const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(60); state() < 0;)
        if (const bool over = ended(); over || std::chrono::steady_clock::now() > until) {
            std::fprintf(stderr, "no State Management: %s\n", over ? "it has ended" : "not up after 60 s, still running");
            return false;
        }
    return true;
}

static std::atomic<ivx::CarState> core{ivx::CarState::Unknown};
static bool coreHas(ivx::CarState wanted) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (core != wanted && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    return core == wanted;
}

struct Observer { static constexpr const char* kNodeName = "vehicle_observer"; };
static std::string seats(uint64_t* front) {
    using namespace system_vehicle_observer;
    rt::RemoteRef<Observer, 0xD0495201u, 0u> observer;
    if (!observer.connect(2000)) return "nobody";
    const auto r = rt::call<CabinSeats>(observer, CabinSeatsGet{}, 0, 500);
    if (r.tag != rt::CallTag::Reply || r.reply.source != CAR_AREA_STAND_IN) return "no answer";
    std::string out;
    for (size_t i = 0; i < r.reply.seat_count; ++i) {
        const auto& s = r.reply.seat[i];
        out += std::string(s.position) + (s.occupancy == SEAT_TAKEN ? " taken|" : s.occupancy == SEAT_EMPTY ? " empty|" : " ?|");
        if (front && std::string(s.position) == "front_seat") *front = s.stay;
    }
    return out;
}

int main(int, char** argv) {
    using ivx::CarState;
    enum { Running = 2, Parked = 6, Ready = 7, Driving = 8 };
    const std::string file = std::string(std::getenv("TEST_TMPDIR")) + "/vehicle";
    const auto say = [&](const char* words) { std::ofstream(file) << words; };
    setenv("IVX_VEHICLE_STANDIN", file.c_str(), 1);
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    mux.start();

    ivx::CarWatch watch([](CarState now) { core = now; });  // before there is a State Management
    std::atomic<int> toldHeard{0};  // a plugin's form: told when State Management starts answering, the car unknown still
    ivx::CarWatch plugin([&](CarState now, bool heard) { if (heard && now == CarState::Unknown) ++toldHeard; });
    std::this_thread::sleep_for(std::chrono::seconds(1));
    CHECK(!watch.heard() && core == CarState::Unknown && toldHeard == 0);
    const int sm = start(argv[1]);
    CHECK(up(sm) && becomes(0, 10000));
    const rt::TipcAddr gate{0x8001001Du, 0u};
    rt::cast(test, system_services_sm_SystemBoot{}, gate);
    rt::cast(test, system_services_sm_StartupComplete{}, gate);
    CHECK(becomes(Running, 5000));

    const int car = start(argv[2]);
    std::this_thread::sleep_for(std::chrono::seconds(2));
    CHECK(state() == Running && core == CarState::Unknown && watch.heard());  // it answers, and says nothing of the car
    CHECK(toldHeard == 1);
    for (const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(2); std::chrono::steady_clock::now() < end;)
        CHECK(watch.heard());  // all along, also while a question is out (four of them in these two seconds)
    say("area none\ncar parked\n");
    CHECK(becomes(Parked, 2000));
    std::this_thread::sleep_for(std::chrono::seconds(4));  // longer than State Management waits
    CHECK(state() == Parked && core == CarState::Parked);
    std::puts("PASS nobody knows at first; parked, and it stays so");

    say("car ready\n");
    CHECK(becomes(Ready, 2000) && coreHas(CarState::Ready));
    say("car driving\n");
    CHECK(becomes(Driving, 2000) && coreHas(CarState::Driving));
    say("car flying\n");
    CHECK(becomes(Running, 6000) && coreHas(CarState::Unknown));
    std::puts("PASS ready, driving, and a word that is none: nobody knows");

    uint64_t first = 0, second = 0, third = 0;
    say("");
    CHECK(seats(nullptr) == "driver_seat ?|front_seat ?|rear_seat ?|");
    say("seat front_seat taken\nseat rear_seat empty\nseat driver_seat asleep\n");
    CHECK(seats(&first) == "driver_seat ?|front_seat taken|rear_seat empty|" && first && (seats(&second), second == first));
    say("seat front_seat empty\n");
    std::this_thread::sleep_for(std::chrono::seconds(1));  // nobody asks
    say("seat front_seat taken\ncar parked\n");
    CHECK((seats(&second), second > first));
    std::puts("PASS a seat is not known without its line, and each stay has its number");

    CHECK(becomes(Parked, 2000));
    CHECK(coreHas(CarState::Parked));
    kill(car, SIGKILL);
    CHECK(becomes(Running, 6000) && coreHas(CarState::Unknown));
    std::puts("PASS its end is no parked car");
    const int again = start(argv[2]);
    CHECK(coreHas(CarState::Parked));
    CHECK((seats(&third), third > second));  // the stand-in started again: another stay
    kill(sm, SIGKILL);
    CHECK(coreHas(CarState::Unknown));
    std::puts("PASS State Management's end is none either");
    kill(again, SIGKILL);
    while (wait(nullptr) > 0) {}
    std::fflush(stdout);
    std::_Exit(0);
}
