// Her core as every product has it, with no judge in it (scripts/with-nina test_air): none is asked, and her rules
// decide, as in Nina Live (the owner, 2026-12-24). Only her language model is not real.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina());
    auto& air = rig.plugin("test-air");
    CHECK(rig.start() && rig.show(air, "full") && rig.attached(1));
    if (rig.driven()) return 0;
    const auto zones = [&] { return rig.core->see("test-air")["state"].toObject()["zones"].toArray(); };
    const auto was = zones();
    CHECK(was.size() == 3);
    CHECK(rig.ask("make it 23 degrees for the driver", "air_set", R"({"zone":"driver","celsius":23})", "confirmed").first);
    CHECK(rig.ask("make it 23 degrees in the back", "air_set", R"({"zone":"rear","celsius":23})", "confirmed").first);
    CHECK(zones()[0].toObject()["set"] == 23 && zones()[2].toObject()["set"] == 23 && rig.log("plugin_call").size() == 2);
    CHECK(rig.ask("turn the driver's air off", "air_off", R"({"zone":"driver"})", "confirmed").first);
    std::puts("PASS TP-01 no judge: her rules decide, and what they confirm is done, for every zone");

    CHECK(rig.core->ask(R"(call test-air hand {"zone":"rear","celsius":24})") == R"({"done":true})");
    CHECK(zones()[2].toObject()["set"] == 24);
    std::puts("PASS TP-02 and a person's hand sets it as well");
    CHECK(rig.supervisor->end());
    return 0;
}
