// A plugin with things and the real Nina, all real but her language model (scripts/with-nina test_air): each deed of hers is
// about one zone, and ends as that zone's part of the state says.
#include "Rig.h"

// Her core has a stand-in judge of such deeds, who lets the driver's zone go on: so it is the driver's that is set here, and
// test_air_judge_nina.cpp has the judge itself.
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina());
    auto& air = rig.plugin("test-air");
    CHECK(rig.start() && rig.show(air, "full") && rig.attached(1));
    if (rig.driven()) return 0;
    auto& core = *rig.core;
    const auto zone = [&](int at) { return core.see("test-air")["state"].toObject()["zones"].toArray()[at].toObject(); };
    const auto done = [&](const QString& what) { return core.ask("call test-air " + what) == R"({"done":true})"; };
    const auto calls = [&] { return rig.log("plugin_call").size(); };
    const auto set = [&](const char* name, int celsius, const char* want, const std::function<void()>& meanwhile = {}) {
        return rig.ask(QString("make it %1 degrees for the %2").arg(celsius).arg(name), "air_set",
                       QString(R"({"zone":"%1","celsius":%2})").arg(name).arg(celsius), want, "request", meanwhile);
    };

    auto [right, said] = set("driver", 23, "confirmed");
    CHECK(right && zone(0)["set"] == 23 && zone(1)["set"] == 21 && zone(2)["setPhase"] == "none");
    CHECK(done(R"(hand {"zone":"rear","celsius":24})") && zone(2)["set"] == 24);
    std::tie(right, said) = set("driver", 22, "confirmed");
    CHECK(right && zone(0)["set"] == 22 && zone(2)["set"] == 24);
    std::tie(right, said) = set("driver", 23, "confirmed");
    CHECK(right && zone(0)["set"] == 23);
    std::puts("PASS TN-01 she sets one zone: sent, then confirmed by that zone's part of the state; the others stay");

    auto made = calls();
    std::tie(right, said) = rig.ask("make it warm in the boot", "air_set", R"({"zone":"boot","celsius":22})", "refused");
    CHECK(right && said.contains("driver") && said.contains("rear") && calls() == made);
    std::puts("PASS TN-02 a zone that there is not: refused with those that there are, and the plugin is not asked");

    CHECK(done(R"(car {"takes":"refused"})"));
    std::tie(right, said) = set("driver", 25, "failed");
    CHECK(right && zone(0)["set"] == 23);
    std::puts("PASS TN-03 the car says no: it failed");

    CHECK(done(R"(car {"takes":"notSeen"})"));
    std::tie(right, said) = set("driver", 25, "unknown");
    CHECK(right && zone(0)["set"] == 23 && said.contains("cannot be seen") && !said.contains("overtaken by"));
    std::puts("PASS TN-04 the car says nothing: not known, and not said to be done");

    std::tie(right, said) = set("driver", 26, "unknown", [&] {
        if (Rig::wait([&] { return zone(0)["setPhase"] == "asked"; }, 20000)) done(R"(hand {"zone":"driver","celsius":18})");
    });
    CHECK(zone(0)["setPhase"] == "overtaken" && zone(0)["set"] == 18);
    CHECK(right && said.contains("overtaken by"));
    std::puts("PASS TN-05 somebody's hand while hers is open: overtaken, and the hand's value stays");

    CHECK(done(R"(car {"takes":"confirmed"})"));
    std::tie(right, said) = rig.ask("turn the driver's air off", "air_off", R"({"zone":"driver"})", "confirmed");
    CHECK(right && !zone(0)["on"].toBool() && zone(2)["on"].toBool());
    made = calls();
    std::tie(right, said) = rig.ask("turn the driver's air off", "air_off", R"({"zone":"driver"})", "refused");
    CHECK(right && said.contains("do not try another way") && calls() == made);
    std::puts("PASS TN-06 one zone off; off once more is refused by its rules, of that zone's own state");
    CHECK(rig.supervisor->end());
    return 0;
}
