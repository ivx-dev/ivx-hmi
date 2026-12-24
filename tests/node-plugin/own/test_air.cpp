// The stand-in for a car's air: what becomes of a request on one setting of one zone, by its process.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& air = rig.plugin("test-air");
    CHECK(rig.start() && rig.show(air, "full"));
    auto& core = *rig.core;
    const auto zone = [&](int at) { return core.see("test-air")["state"].toObject()["zones"].toArray()[at].toObject(); };
    const auto call = [&](const QString& what) { return core.ask("call test-air " + what); };
    const auto done = [&](const QString& what) { return call(what) == R"({"done":true})"; };
    const auto becomes = [&](int at, const char* phase, int set) {
        const bool ok = Rig::wait([&] { return zone(at)["setPhase"] == phase && zone(at)["set"] == set; });
        if (!ok) qCritical() << zone(at) << "not" << phase << set;
        return ok;
    };
    const auto passenger = zone(1), rear = zone(2);
    CHECK(zone(0)["name"] == "driver" && passenger["name"] == "passenger" && rear["name"] == "rear" && zone(0)["setPhase"] == "none");

    // The state that a call led to is there before its answer: so it is seen as asked.
    CHECK(done(R"(set {"zone":"driver","celsius":23})") && zone(0)["setPhase"] == "asked" && zone(0)["set"] == 21);
    CHECK(becomes(0, "confirmed", 23) && zone(0)["fanPhase"] == "none" && zone(1) == passenger && zone(2) == rear);
    CHECK(done(R"(fan {"zone":"driver","percent":0})") && zone(0)["setPhase"] == "confirmed" && zone(0)["fanPhase"] == "asked");
    CHECK(Rig::wait([&] { return zone(0)["fanPhase"] == "confirmed" && zone(0)["fan"] == 0; }));
    std::puts("PASS TA-01 asked before it is answered, then confirmed; of that zone and that setting alone");

    CHECK(done(R"(car {"takes":"refused"})") && done(R"(set {"zone":"driver","celsius":25})") && becomes(0, "refused", 23) && zone(0)["readOnly"].toBool());
    CHECK(done(R"(car {"takes":"notSeen"})") && done(R"(set {"zone":"driver","celsius":26})") && !zone(0)["readOnly"].toBool());
    CHECK(becomes(0, "notSeen", 23));
    std::puts("PASS TA-02 the car says no, or nothing: what is set stays as the car had it");

    CHECK(done(R"(car {"takes":"confirmed"})") && done(R"(set {"zone":"driver","celsius":26})") && done(R"(hand {"zone":"driver","celsius":19})"));
    CHECK(becomes(0, "overtaken", 19));
    QTest::qWait(600);
    CHECK(becomes(0, "overtaken", 19));  // the car's answer to it is nobody's now
    CHECK(done(R"(hand {"zone":"rear","celsius":20})") && zone(2)["setPhase"] == "none");  // nothing was asked there
    CHECK(done(R"(set {"zone":"driver","celsius":24})") && done(R"(set {"zone":"driver","celsius":17})") && becomes(0, "confirmed", 17));
    CHECK(done(R"(set {"zone":"driver","celsius":18})") && done(R"(off {"zone":"driver"})") && becomes(0, "overtaken", 17) && !zone(0)["on"].toBool());
    std::puts("PASS TA-03 a hand on the knob, or off, overtakes what was asked; of two requests the last one counts");

    const auto before = core.see("test-air");
    for (const char* wrong : {R"(set {"zone":"driver","celsius":40})", R"(set {"zone":"boot","celsius":20})", R"(fan {"zone":"rear","percent":101})", R"(car {"takes":"asked"})"})
        CHECK(call(wrong) == R"({"done":false})");
    CHECK(core.see("test-air") == before);
    std::puts("PASS TA-04 a zone or a value that there is not: no, and nothing changes");
    CHECK(rig.supervisor->end());
    return 0;
}
