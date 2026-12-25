// What is refused as the car is: every signal of the table, every state, every word.
#include "Conditions.h"

#include <cstdio>
#include <cstdlib>
#include <string>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::vehicle;
using conditions::refused;

int main() {
    const std::vector<std::string_view> words{"INACTIVE", "CLOSE", "OPEN", "ONE_SHOT_CLOSE", "ONE_SHOT_OPEN", "TILT_UP", "TILT_DOWN"};
    enum { Inactive, Close, Open, ShutAll, OpenAll, TiltUp, TiltDown };
    const auto word = [&](const std::string& path) { return Row{path, Kind::Word, 0, 6, true, words}; };
    const auto yes = [](const std::string& path) { return Row{path, Kind::Switch, 0, 1, true}; };
    const auto place = [](const std::string& path) { return Row{path, Kind::Whole, 0, 100, true}; };

    // Doors, trunk, hood and their locks: from here only while the car is parked. Standing is not parked, and nobody having said is not.
    std::vector<std::string> doors{"Vehicle.Body.Hood.", "Vehicle.Body.Trunk.Front.", "Vehicle.Body.Trunk.Rear."};
    for (const char* at : {"Row1.DriverSide.", "Row1.PassengerSide.", "Row2.DriverSide.", "Row2.PassengerSide."}) doors.push_back(std::string("Vehicle.Cabin.Door.") + at);
    for (const auto& door : doors) {
        const auto open = door + "IsOpen", lock = door + "IsLocked", turn = door + "Switch", at = door + "Position";
        for (const auto car : {Car::Unknown, Car::Ready, Car::Driving, Car::Parked}) {
            const bool no = car != Car::Parked;
            for (float value : {0.f, 1.f}) CHECK(refused(yes(open), value, car) == no);
            if (door != doors[0]) for (float value : {0.f, 1.f}) CHECK(refused(yes(lock), value, car) == no);
            for (float value : {0.f, 40.f, 100.f}) CHECK(refused(place(at), value, car) == no);
            for (int w : {Close, Open, ShutAll, OpenAll}) CHECK(refused(word(turn), float(w), car) == no);
            CHECK(!refused(word(turn), Inactive, car));  // what moves may always be stopped
            // A plugin whose row has another kind, or words of its own, does not come round it.
            CHECK(refused(Row{open, Kind::Whole, 0, 1, true}, 1, car) == no);
            CHECK(refused(Row{turn, Kind::Word, 0, 0, true, {"AJAR"}}, 0, car) == no);
        }
    }
    std::puts("PASS VC-01 a door, the trunk, the hood and a lock are moved from here only while the car is parked");

    // A window and the roof may be opened while it drives, and not while nobody knows how the car is; they may always be shut.
    for (const std::string b : {"Vehicle.Cabin.Door.Row1.DriverSide.Window.", "Vehicle.Cabin.Door.Row2.PassengerSide.Window.", "Vehicle.Cabin.Sunroof."})
        for (const auto car : {Car::Unknown, Car::Ready, Car::Driving, Car::Parked}) {
            const bool no = car == Car::Unknown;
            for (int w : {Open, OpenAll, TiltUp}) CHECK(refused(word(b + "Switch"), float(w), car) == no);
            for (int w : {Inactive, Close, ShutAll, TiltDown}) CHECK(!refused(word(b + "Switch"), float(w), car));
            if (b.find("Window") != b.npos) CHECK(refused(place(b + "Position"), 0, car) == no && refused(place(b + "Position"), 50, car) == no);  // which end is open nobody has said
        }
    std::puts("PASS VC-02 a window and the roof are not opened while nobody knows how the car is, and may always be shut by their switch");

    // The two flaps: opened as a door is.
    for (const char* flap : {"Vehicle.Powertrain.FuelSystem.IsFuelPortFlapOpen", "Vehicle.Powertrain.TractionBattery.Charging.ChargingPort.AnyPosition.IsFlapOpen"})
        CHECK(refused(yes(flap), 1, Car::Ready) && refused(yes(flap), 1, Car::Unknown) && !refused(yes(flap), 1, Car::Parked) && !refused(yes(flap), 0, Car::Driving));
    // No condition: a seat (the owner's word), the climate, a shade, what is not known here at all.
    for (const char* free : {"Vehicle.Cabin.Seat.Row1.DriverSide.Position", "Vehicle.Cabin.HVAC.Station.Row1.Driver.FanSpeed", "Vehicle.Cabin.Door.Row1.DriverSide.Shade.Position"})
        CHECK(!conditions::of(free) && !refused(place(free), 50, Car::Unknown));
    std::puts("PASS VC-03 the flaps are opened as a door is; a seat, the climate and a shade have no condition");
}
