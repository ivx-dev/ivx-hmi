// The connection with the KUKSA Databroker itself: broker_test DATABROKER TESTDATA
#include "Broker.h"
#include "Databroker.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); if (databroker) databroker->end(SIGKILL); std::_Exit(1); } } while (0)

using namespace std::chrono_literals;
using ivx::vehicle::Broker;

static test::Databroker* databroker = nullptr;

static bool within(int ms, auto condition) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (!condition()) {
        if (std::chrono::steady_clock::now() > until) return false;
        std::this_thread::sleep_for(20ms);
    }
    return true;
}

int main(int, char** argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    test::Databroker broker_itself{argv[1], argv[2]};
    databroker = &broker_itself;
    const std::string Cabin = "AmbientAirTemperature", Driver = "Station.Row1.Driver.Temperature";
    std::mutex mutex;
    std::string log;
    const auto says = [&](const std::string& words) { std::lock_guard lock(mutex); return log.find(words) != std::string::npos; };
    const auto start_log = [&] { std::lock_guard lock(mutex); log.clear(); };
    const auto listener = [&](const std::string& token) {
        return std::make_unique<Broker>(Broker::To{databroker->address(), "", "", token}, [&](const std::string& words) {
            std::printf("  %s\n", words.c_str());
            std::lock_guard lock(mutex);
            log += words + "\n";
        });
    };

    databroker->start();
    test::Provider provider(*databroker);
    CHECK(provider.number(Cabin, 21.5f));  // before anybody listens
    auto broker = listener(databroker->data + "/reader.token");
    CHECK(within(5000, [&] { return says("reading 6 of 8; not Vehicle.Cabin.HVAC.Station.Row2.Driver.Temperature (denied) Vehicle.Cabin.Seat.Row2.DriverSide.OccupancyStatus (denied)"); }));
    std::this_thread::sleep_for(300ms);
    CHECK(!broker->now()[0]);
    CHECK(provider.number(Cabin, 21.5f) && within(1000, [&] { return broker->now()[0] == 21.5f; }));
    CHECK(provider.number(Driver, 22.f) && provider.fan(0) && within(1000, [&] { return broker->now()[1] == 22.f && broker->now()[4] == 0.f; }));
    CHECK(provider.number("Station.Row2.Driver.Temperature", 25.f) && !broker->now()[2]);
    std::puts("PASS VO-01 what it held is not taken; what is published is; a path that is refused costs no other");

    CHECK(provider.none(Cabin) && within(1000, [&] { return !broker->now()[0]; }) && broker->now()[1] == 22.f);
    CHECK(provider.none("Station.Row1.Driver.FanSpeed") && within(1000, [&] { return !broker->now()[4]; }));  // and not 0, off
    CHECK(provider.number(Cabin, 20.f) && within(1000, [&] { return broker->now()[0] == 20.f; }));
    for (int i = 0; i < 7; ++i) {
        CHECK(provider.number(Driver, 22.f));
        std::this_thread::sleep_for(1s);
    }
    CHECK(!broker->now()[0] && broker->now()[1] == 22.f);
    std::puts("PASS VO-02 'no value' and a provider that is silent for five seconds leave no number");

    for (const int signal : {SIGKILL, SIGTERM}) {  // SIGTERM: the stream ends without an error
        CHECK(provider.number(Cabin, 20.f) && within(1000, [&] { return broker->now()[0] == 20.f; }));
        start_log();
        databroker->end(signal);
        CHECK(within(1000, [&] { return !broker->now()[0] && !broker->now()[1]; }) && within(2500, [&] { return says("lost"); }));
        databroker->start();
        CHECK(within(8000, [&] { return says("reading 6 of 8"); }) && !broker->now()[0]);
        CHECK(within(5000, [&] { return provider.number(Cabin, 23.f) && (std::this_thread::sleep_for(100ms), broker->now()[0] == 23.f); }));
    }
    std::puts("PASS VO-03 the Databroker is killed, and ended in order: no number at once, and it listens again");

    start_log();
    CHECK(provider.number(Cabin, 20.f) && within(1000, [&] { return broker->now()[0] == 20.f; }));
    ::kill(databroker->pid, SIGSTOP);
    CHECK(within(2500, [&] { return !broker->now()[0]; }) && within(1000, [&] { return says("lost"); }));  // sooner than its age
    ::kill(databroker->pid, SIGCONT);
    CHECK(within(8000, [&] { return says("reading 6 of 8"); }));
    CHECK(within(3000, [&] { return provider.number(Cabin, 24.f) && (std::this_thread::sleep_for(100ms), broker->now()[0] == 24.f); }));
    std::puts("PASS VO-04 the Databroker hangs: the question a second notices");

    {
        using Sent = Broker::Sent;
        CHECK(broker->set(1, 23.5f) == Sent::ReadOnly);  // no token for it
        const auto both = std::make_unique<Broker>(Broker::To{databroker->address(), "", "", databroker->data + "/reader.token", databroker->data + "/actuate.token"},
                                                   [](const std::string&) {});
        CHECK(both->set(1, 23.5f) == Sent::Unavailable);  // nobody provides it
        {
            test::Carrier vehicle(provider);
            CHECK(vehicle.ready && within(5000, [&] { return provider.fan(10) && (std::this_thread::sleep_for(100ms), both->now()[4] == 10.f); }));
            CHECK(both->set(1, 23.5f) == Sent::Taken && within(1000, [&] { return both->now()[1] == 23.5f; }));
            CHECK(both->set(4, 60) == Sent::Taken && within(1000, [&] { return both->now()[4] == 60.f; }));
            CHECK(both->set(3, 20) == Sent::ReadOnly && both->set(0, 20) == Sent::ReadOnly);  // the rear; what is measured
            ::kill(databroker->pid, SIGSTOP);
            CHECK(both->set(1, 19) == Sent::Lost);
            ::kill(databroker->pid, SIGCONT);
        }
        CHECK(within(3000, [&] { return both->set(1, 21) == Sent::Unavailable; }));  // the vehicle is gone again
        std::puts("PASS VO-06 a setting is handed to whoever provides it; without a token, a provider or a grant the answer says so");
    }
    broker.reset();  // ends, with the stream open
    start_log();
    broker = listener("/no/token");
    CHECK(within(3000, [&] { return says("Databroker unix:"); }) && !says("reading") && provider.number(Cabin, 20.f) && !broker->now()[0]);
    broker.reset();
    std::puts("PASS VO-05 without a token nothing is read");
    return 0;
}
