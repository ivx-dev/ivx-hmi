// The weather: nothing before the person's yes, and what the view says of it (../plugin_check.cpp has the rest).
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& weather = rig.plugin("weather");
    CHECK(rig.start() && rig.show(weather, "full"));
    auto& core = rig.core;
    const auto phase = [&](const char* word) {
        return Rig::wait([&] { return core->see("weather")["state"].toObject()["phase"] == word; }, 5000);
    };
    CHECK(phase("off") && core->says("weather", "weather.answer", "Yes, send the area"));
    const auto first = core->see("weather")["revision"].toInteger();
    QTest::qWait(2500);
    CHECK(core->see("weather")["revision"].toInteger() == first);
    std::puts("PASS WE-01 it starts with a no, and says nothing while nothing changes");

    CHECK(core->press("weather", "weather.play") && phase("noPlace"));
    CHECK(core->says("weather", "weather.status", "The car does not know where it is."));
    CHECK(core->press("weather", "weather.play") && phase("off"));
    std::puts("PASS WE-02 a yes and a no from the view");

    CHECK(core->press("weather", "weather.play") && phase("noPlace"));
    CHECK(rig.kill(weather) && phase("off"));
    std::puts("PASS WE-03 a yes does not outlive its process");
    return 0;
}
