// The connection with the KUKSA Databroker itself: broker_test DATABROKER TESTDATA
#include "Broker.h"
#include "Databroker.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <thread>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); if (databroker) databroker->end(SIGKILL); std::_Exit(1); } } while (0)

using namespace std::chrono_literals;
using ivx::vehicle::Broker;

static test::Databroker* databroker = nullptr;

// As the Vehicle Observer has them (../Cabin.h).
static const std::vector<ivx::vehicle::Row> Rows = [] {
    using ivx::vehicle::Kind;
    const std::vector<std::string_view> sits{"EMPTY", "OCCUPIED"};
    return std::vector<ivx::vehicle::Row>{
        {"Vehicle.Cabin.HVAC.AmbientAirTemperature", Kind::Float, -60, 100},
        {"Vehicle.Cabin.HVAC.Station.Row1.Driver.Temperature", Kind::Float, 0, 50, true},
        {"Vehicle.Cabin.HVAC.Station.Row1.Passenger.Temperature", Kind::Float, 0, 50, true},
        {"Vehicle.Cabin.HVAC.Station.Row2.Driver.Temperature", Kind::Float, 0, 50},
        {"Vehicle.Cabin.HVAC.Station.Row1.Driver.FanSpeed", Kind::Whole, 0, 100, true},
        {"Vehicle.Cabin.Seat.Row1.DriverSide.OccupancyStatus", Kind::Word, 0, 1, false, sits, 3000, true},
        {"Vehicle.Cabin.Seat.Row1.PassengerSide.OccupancyStatus", Kind::Word, 0, 1, false, sits, 3000, true},
        {"Vehicle.Cabin.Seat.Row2.DriverSide.OccupancyStatus", Kind::Word, 0, 1, false, sits, 3000, true},
    };
}();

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
        return std::make_unique<Broker>(Broker::To{databroker->address(), "", "", token}, Rows, [&](const std::string& words) {
            std::printf("  %s\n", words.c_str());
            std::lock_guard lock(mutex);
            log += words + "\n";
        });
    };

    databroker->start();
    CHECK(databroker->up());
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
        CHECK(databroker->up());
        CHECK(within(8000, [&] { return says("reading 6 of 8"); }) && !broker->now()[0]);
        CHECK(within(5000, [&] { return provider.number(Cabin, 23.f) && (std::this_thread::sleep_for(100ms), broker->now()[0] == 23.f); }));
    }
    std::puts("PASS VO-03 the Databroker is killed, and ended in order: no number at once, and it listens again");

    start_log();
    CHECK(provider.number(Cabin, 20.f) && within(1000, [&] { return broker->now()[0] == 20.f; }));
    databroker->hang();
    CHECK(within(2500, [&] { return !broker->now()[0]; }) && within(1000, [&] { return says("lost"); }));  // sooner than its age
    ::kill(databroker->pid, SIGCONT);
    CHECK(within(8000, [&] { return says("reading 6 of 8"); }));
    CHECK(within(3000, [&] { return provider.number(Cabin, 24.f) && (std::this_thread::sleep_for(100ms), broker->now()[0] == 24.f); }));
    std::puts("PASS VO-04 the Databroker hangs: the question a second notices");

    {
        using Sent = Broker::Sent;
        CHECK(broker->set(1, 23.5f) == Sent::ReadOnly);  // no token for it
        const auto both = std::make_unique<Broker>(Broker::To{databroker->address(), "", "", databroker->data + "/reader.token", databroker->data + "/actuate.token"},
                                                   Rows, [](const std::string&) {});
        CHECK(both->set(1, 23.5f) == Sent::Unavailable);  // nobody provides it
        {
            test::Carrier vehicle(provider);
            CHECK(vehicle.ready && within(5000, [&] { return provider.fan(10) && (std::this_thread::sleep_for(100ms), both->now()[4] == 10.f); }));
            CHECK(both->set(1, 23.5f) == Sent::Taken && within(1000, [&] { return both->now()[1] == 23.5f; }));
            CHECK(both->set(4, 60) == Sent::Taken && within(1000, [&] { return both->now()[4] == 60.f; }));
            CHECK(both->set(1, 50.5f) == Sent::Unavailable && both->set(1, NAN) == Sent::Unavailable);  // out of its limits
            CHECK(both->set(3, 20) == Sent::ReadOnly && both->set(0, 20) == Sent::ReadOnly);  // the rear; what is measured
            databroker->hang();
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

    // A switch and a word, by a table of its own. This Databroker asks for no token: those of testdata/ know neither path.
    {
        using ivx::vehicle::Kind;
        using Sent = Broker::Sent;
        databroker->end(SIGKILL);
        databroker->open = true;
        databroker->start();
        CHECK(databroker->up());
        const std::vector<ivx::vehicle::Row> rows{
            {"Vehicle.Cabin.HVAC.IsAirConditioningActive", Kind::Switch, 0, 1, true},
            {"Vehicle.Cabin.HVAC.Station.Row1.Driver.AirDistribution", Kind::Word, 0, 1, true, {"UP", "DOWN"}},  // this one knows no MIDDLE
            {"Vehicle.Cabin.HVAC.IsAirConditioningActive", Kind::Whole, 0, 1},  // another type than it has
        };
        Broker its({databroker->address(), "", "", "", databroker->data + "/actuate.token"}, rows, [](const std::string& words) { std::printf("  %s\n", words.c_str()); });
        const auto put = [&](const char* path, auto fill) { return provider.put(path, [&](auto& p) { fill(*p.mutable_value()); }); };
        const auto on = [&](bool is) { return put("IsAirConditioningActive", [&](auto& v) { v.set_bool_(is); }); };
        const auto to = [&](const char* where) { return put("Station.Row1.Driver.AirDistribution", [&](auto& v) { v.set_string(where); }); };
        CHECK(within(8000, [&] { return on(true) && (std::this_thread::sleep_for(100ms), its.now()[0] == 1.f); }) && !its.now()[2]);
        CHECK(on(false) && within(1000, [&] { return its.now()[0] == 0.f; }));  // off is known, and not nothing
        CHECK(to("DOWN") && within(1000, [&] { return its.now()[1] == 1.f; }) && to("UP") && within(1000, [&] { return its.now()[1] == 0.f; }));
        CHECK(to("MIDDLE") && within(1000, [&] { return !its.now()[1]; }));
        test::Carrier vehicle(provider, {"IsAirConditioningActive", "Station.Row1.Driver.AirDistribution"});
        CHECK(vehicle.ready && its.set(0, 1) == Sent::Taken && within(1000, [&] { return its.now()[0] == 1.f; }));
        CHECK(its.set(1, 1) == Sent::Taken && within(1000, [&] { return its.now()[1] == 1.f; }) && its.set(1, 2) == Sent::Unavailable);
        CHECK(vehicle.actuated == 2);
        // The conditions, at the Databroker itself: nothing of what is refused comes to whoever provides the door.
        {
            using ivx::vehicle::Car;
            auto car = std::make_shared<std::atomic<Car>>(Car::Unknown);
            auto asked = std::make_shared<std::atomic<int>>(0);
            const std::string trunk = "Vehicle.Body.Trunk.Rear.IsOpen";
            test::Carrier doors(provider, {trunk});
            const std::vector<ivx::vehicle::Row> door{{trunk, Kind::Switch, 0, 1, true}, rows[0]};
            Broker::To to{databroker->address(), "", "", "", databroker->data + "/actuate.token"};
            Broker nobody(to, door, [](const std::string&) {});
            to.car = [car, asked] { ++*asked; return car->load(); };
            Broker ours(to, door, [](const std::string&) {});
            CHECK(doors.ready && nobody.set(0, 1) == Sent::NotNow);     // whoever does not say how the car is
            for (const auto is : {Car::Unknown, Car::Ready, Car::Driving}) {
                *car = is;
                for (float value : {0.f, 1.f}) CHECK(ours.set(0, value) == Sent::NotNow);
            }
            CHECK(doors.actuated == 0 && *asked == 6);
            *car = Car::Parked;
            CHECK(ours.set(0, 1) == Sent::Taken && within(1000, [&] { return doors.actuated == 1; }));
            *car = Car::Driving;                                        // asked anew each time
            CHECK(ours.set(0, 0) == Sent::NotNow && doors.actuated == 1 && *asked == 8);
            CHECK(ours.set(1, 1) == Sent::Taken && *asked == 8);        // no condition: nobody is asked
            std::puts("PASS VC-04 a door is asked for only while the car is parked; else nothing of it reaches the Databroker");
        }
        // A list of words: an empty one is known, and not the same as nothing.
        Broker faults({databroker->address(), "", "", "", ""}, {{"Vehicle.Diagnostics.DTCList", Kind::List, 0, 3}}, [](const std::string&) {});
        const auto list = [&](std::vector<std::string> all) {
            return put("Vehicle.Diagnostics.DTCList", [&](auto& v) { v.mutable_string_array(); for (const auto& one : all) v.mutable_string_array()->add_values(one); });
        };
        using Words = std::vector<std::string>;
        CHECK(within(8000, [&] { return list({}) && (std::this_thread::sleep_for(100ms), faults.now()[0] == 0.f); }) && faults.now()[0]->list.empty());
        CHECK(list({"B1A00", "C0101"}) && within(1000, [&] { return faults.now()[0] && faults.now()[0]->list == Words{"B1A00", "C0101"}; }) && faults.now()[0] == 2.f);
        CHECK(list({"1", "2", "3", "4"}) && within(1000, [&] { return !faults.now()[0]; }));  // more than the row allows
        // An attribute that was said before anybody listened, and is said again and again: the Databroker tells of it once.
        const auto brand = [&](const char* is) { return put("Vehicle.VehicleIdentification.Brand", [&](auto& v) { v.set_string(is); }); };
        const char* const Brand = "Vehicle.VehicleIdentification.Brand";
        CHECK(brand("IVX") && brand("IVX"));
        ivx::vehicle::Row fixed{Brand, Kind::Word, 0, 1, false, {"OTHER", "IVX"}};
        Broker moving({databroker->address(), "", "", "", ""}, {fixed}, [](const std::string&) {});
        fixed.fixed = true;
        Broker standing({databroker->address(), "", "", "", ""}, {fixed}, [](const std::string&) {});
        CHECK(within(8000, [&] { return brand("IVX") && standing.now()[0] == 1.f; }));
        for (int i = 0; i < 70; ++i) CHECK(brand("IVX") && (std::this_thread::sleep_for(100ms), standing.now()[0] == 1.f) && !moving.now()[0]);     // longer than an age
        CHECK(brand("OTHER") && within(1000, [&] { return standing.now()[0] == 0.f; }));
        std::puts("PASS VO-09 a car's attribute counts although nothing is ever published of it again");
        std::puts("PASS VO-08 a list of words is read; an empty one is an answer");
        std::puts("PASS VO-07 a switch and a word are read and asked for; a word or a type that the table does not have is no reading");
    }
    return 0;
}
