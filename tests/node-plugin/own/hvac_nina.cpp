// The cabin's air with Nina, all real but her language model (scripts/with-nina hvac): she reads it and has no deed in it.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina());
    auto& hvac = rig.plugin("hvac");
    CHECK(rig.vehicle("air cabin 21.5 - -\nair driver - 22 0\nair rear - - -\n") && rig.start() && rig.show(hvac, "full") && rig.attached(1));
    CHECK(rig.core->says("hvac", "hvac.line", "the car's cabin", 5000));
    const auto now = [&](const char* line) { return rig.ask(line, "hvac_now", "{}", "ok").second.remove('\\'); };

    const auto air = now("how warm is it in here");
    CHECK(air.contains("\"driver\"") && air.contains("21.5") && air.contains("\"set_celsius\":[22]") && air.contains("\"fan_percent\":[0]") && air.contains("\"stand_in\":true"));
    CHECK(air.contains("\"rear\"") && air.count("celsius\"") == 2);
    std::puts("PASS HN-01 she reads each zone; a fan that is off is 0, and what is not known is not there");

    CHECK(rig.vehicle("air none\n") && rig.core->says("hvac", "hvac.line", "no sensor yet", 5000));
    CHECK(!now("and now").contains("celsius\""));
    std::puts("PASS HN-02 the car tells nothing of its air: no old number is hers");

    const auto said = rig.ask("make it warmer", "hvac_warmer", R"({"zone":"driver"})", "error").second;
    CHECK(said.contains("the tool declared to her: false") && said.contains("nothing was done"));
    std::puts("PASS HN-03 she has no deed on the air");
    return 0;
}
