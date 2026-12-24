// Her core as every product has it, with no judge in it (scripts/with-nina test_air): a deed on the cabin's air is judged
// first in a car, so none is done. Only her language model is not real.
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
    const auto refused = [&](const char* line, const char* tool, const char* arguments) {
        const auto [right, said] = rig.ask(line, tool, arguments, "refused");
        if (!said.contains("what judges a deed like this")) qCritical() << said;
        return right && said.contains("what judges a deed like this") && said.contains("is not there") && zones() == was;
    };
    CHECK(refused("make it 23 degrees for the driver", "air_set", R"({"zone":"driver","celsius":23})"));
    CHECK(refused("make it 23 degrees in the back", "air_set", R"({"zone":"rear","celsius":23})"));
    CHECK(refused("turn the driver's air off", "air_off", R"({"zone":"driver"})"));
    CHECK(rig.log("plugin_call").isEmpty());
    std::puts("PASS TP-01 no judge: heating is refused as a fault here, for every zone, and the plugin is not called");

    CHECK(rig.core->ask(R"(call test-air hand {"zone":"rear","celsius":24})") == R"({"done":true})");
    CHECK(zones()[2].toObject()["set"] == 24);
    std::puts("PASS TP-02 and a person's hand sets it all the same");
    CHECK(rig.supervisor->end());
    return 0;
}
