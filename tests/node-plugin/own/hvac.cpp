// The cabin's air: what the Vehicle Observer says, and nothing that it does not say (../plugin_check.cpp has the rest).
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& hvac = rig.plugin("hvac");
    CHECK(rig.start() && rig.show(hvac, "card"));
    auto& core = rig.core;
    const auto card = [&](const char* line, int ms = 5000) { return core->says("hvac", "hvac.line", line, ms); };

    CHECK(card("Stand-in: cabin 22.5° · driver fan 40 %"));
    QTest::qWait(5000);  // its ground is there
    CHECK(core->ask("grab hvac card") == "ok");
    std::puts("PASS HV-01 the card is Nina Live's line: what is measured, the fan, and that it is a stand-in");

    CHECK(rig.vehicle("air cabin 400 21 5\nair driver 19 21 0\nair rear 19 60 30\nair roof 1 2 3\n"));
    CHECK(card("Stand-in: cabin – · driver fan off"));
    CHECK(rig.show(hvac, "full") && core->says("hvac", "hvac.standIn", "Stand-in: not this car's air"));
    const auto zones = core->see("hvac")["state"].toObject()["zones"].toArray();
    CHECK(zones.size() == 3 && zones[0].toObject().size() == 1 && zones[2].toObject().size() == 1);
    CHECK(!zones[1].toObject().contains("celsius") && zones[1].toObject()["set"].toDouble() == 21 && zones[1].toObject()["fan"].toInt(-1) == 0);
    std::puts("PASS HV-02 what is not known, cannot be or is not read in a vehicle is absent, not 0; a fan at 0 is off");

    CHECK(rig.vehicle("air cabin -0.5 - -\nair driver - 21 0\nair rear - 21 -\n") && core->says("hvac", "hvac.zones.driver", "driver|set 21.0°|fan off") &&
          core->says("hvac", "hvac.zones.cabin", "cabin|-0.5°"));
    const auto revision = [&] { return core->see("hvac")["revision"].toInteger(); };
    const auto before = revision();
    CHECK(rig.vehicle("air cabin -0.52 - -\nair driver - 21 0\nair rear - 21.04 -\n"));  // the same to a tenth
    QTest::qWait(3000);
    CHECK(revision() == before);
    CHECK(rig.vehicle("air cabin 19 - -\nair driver - 21 100\nair passenger - 20.5 -\nair rear - 22 -\n"));
    CHECK(Rig::wait([&] { return revision() == before + 1; }));
    CHECK(core->ask("grab hvac full") == "ok");
    std::puts("PASS HV-03 a change is told once, and what is no change is not told");

    CHECK(rig.vehicle("air none\n") && rig.show(hvac, "card") && card("no sensor yet"));
    CHECK(rig.vehicle("air cabin 19 - -\n") && card("Stand-in: cabin 19.0°"));
    // The observer hangs: what it said last is not shown as what is.
    const int observer = rig.vehiclePid();
    CHECK(observer && ::kill(observer, SIGSTOP) == 0 && card("no sensor yet"));
    CHECK(card("Stand-in: cabin 19.0°", 20000) && rig.vehiclePid() != observer);
    std::puts("PASS HV-04 an observer that is silent leaves no number behind, and the next one is asked");
    return 0;
}
