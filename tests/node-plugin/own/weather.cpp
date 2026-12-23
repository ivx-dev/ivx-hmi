// The weather: nothing before the person's yes, and what the view says of it (../plugin_check.cpp has the rest).
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& weather = rig.plugin("weather");
    CHECK(rig.area("none") && rig.start() && rig.show(weather, "full"));
    auto& core = rig.core;
    const auto phase = [&](const char* word, int ms = 5000) {
        return Rig::wait([&] { return core->see("weather")["state"].toObject()["phase"] == word; }, ms);
    };
    const auto asked = [&] { return rig.supervisor->logged.contains("the area in tenths of a degree"); };
    CHECK(phase("off") && core->says("weather", "weather.answer", "Yes, send the area"));
    const auto first = core->see("weather")["revision"].toInteger();
    QTest::qWait(6500);
    CHECK(core->see("weather")["revision"].toInteger() == first && !asked());
    std::puts("PASS WE-01 it starts with a no, says nothing while nothing changes, and does not ask where the car is");

    CHECK(core->press("weather", "weather.play") && phase("noPlace") && Rig::wait(asked));
    CHECK(core->says("weather", "weather.status", "The car does not know where it is.") && core->says("weather", "weather.place", ""));
    std::puts("PASS WE-02 a yes, and nobody knows where the car is");

    CHECK(rig.area("485 23") && phase("loading", 8000));
    CHECK(core->says("weather", "weather.place", "Not the car's place: a stand-in for tests"));
    std::puts("PASS WE-03 the place is known, and the screen says that it is a stand-in's");

    CHECK(core->press("weather", "weather.play") && phase("off") && core->says("weather", "weather.place", ""));
    std::puts("PASS WE-04 a no: the place is forgotten");

    CHECK(core->press("weather", "weather.play") && phase("loading"));
    CHECK(rig.kill(weather) && phase("off"));
    std::puts("PASS WE-05 a yes does not outlive its process");
    return 0;
}
