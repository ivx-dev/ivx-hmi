// The climate: what the vehicle reports through the Databroker itself, and nothing that it does not report; what is asked
// for is done when it reports it (vehicle/link/simulator.cc; ../plugin_check.cpp has the rest).
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& hvac = rig.plugin("hvac");
    CHECK(rig.start() && rig.show(hvac, "card"));
    auto& core = rig.core;
    const auto card = [&](const char* line, int ms = 5000) { return core->says("hvac", "hvac.line", line, ms); };

    const auto numbers = [&](const char* both, int ms = 5000) { return core->says("hvac", "hvac.numbers", both, ms); };
    CHECK(numbers("21.5°|22.0°") && card(""));
    QTest::qWait(5000);  // its ground is there
    CHECK(core->ask("grab hvac card") == "ok");
    std::puts("PASS HV-01 the card has the driver's number and the passenger's, and no words");

    CHECK(rig.vehicle("air cabin 400 21 5\nair driver 19 21 0\nair rear 19 60 30\nair roof 1 2 3\n"));
    CHECK(numbers("21.0°|–"));
    CHECK(rig.show(hvac, "full") && core->says("hvac", "hvac.standIn", "Stand-in: not this car's air"));
    CHECK(core->see("hvac")["state"].toObject()["standIn"] == true);  // the line is there hidden as well
    const auto zones = core->see("hvac")["state"].toObject()["zones"].toArray();
    CHECK(zones.size() == 1 && zones[0].toObject()["name"] == "driver");  // a zone of which nothing is known is not there
    CHECK(!zones[0].toObject().contains("celsius") && zones[0].toObject()["set"].toDouble() == 21 && zones[0].toObject()["fan"].toInt(-1) == 0);
    std::puts("PASS HV-02 what is not known, cannot be or is not read in a vehicle is absent, not 0; a fan at 0 is off");

    CHECK(rig.vehicle("air cabin -0.5 - -\nair driver - 21 0\nair rear - 21 -\n") && core->says("hvac", "hvac.zones.driver", "driver|set 21.0°|fan off") &&
          core->says("hvac", "hvac.zones.cabin", "cabin|-0.5°") && core->says("hvac", "hvac.zones.rear", "rear|set 21.0°"));
    const auto revision = [&] { return core->see("hvac")["revision"].toInteger(); };
    const auto before = revision();
    CHECK(rig.vehicle("air cabin -0.52 - -\nair driver - 21 0\nair rear - 21.04 -\n"));  // the same to a tenth
    QTest::qWait(3000);
    CHECK(revision() == before);
    CHECK(rig.vehicle("air cabin 19 - -\nair driver - 21 0\nair rear - 21.04 -\n"));  // one: each signal comes by itself
    CHECK(core->says("hvac", "hvac.zones.cabin", "cabin|19.0°"));
    QTest::qWait(1500);
    CHECK(revision() == before + 1);
    CHECK(rig.vehicle("air cabin 19 - -\nair driver - 21 100\nair passenger - 20.5 -\nair rear - 22 -\n"));
    CHECK(core->says("hvac", "hvac.zones.passenger", "passenger|set 20.5°") && core->says("hvac", "hvac.zones.driver", "driver|set 21.0°|fan 100 %"));
    CHECK(core->ask("grab hvac full") == "ok");
    std::puts("PASS HV-03 a change is told once, and what is no change is not told");

    CHECK(rig.vehicle("air none\n") && rig.show(hvac, "card") && card("no sensor yet"));
    CHECK(rig.vehicle("air driver 19 20.5 -\n") && numbers("20.5°|–"));
    // The Databroker hangs: what it said last is not shown as what is.
    const int databroker = rig.databrokerPid();
    CHECK(databroker && ::kill(databroker, SIGSTOP) == 0 && card("no sensor yet"));
    CHECK(::kill(databroker, SIGKILL) == 0 && numbers("20.5°|–", 20000) && rig.databrokerPid() != databroker);
    std::puts("PASS HV-04 a Databroker that is silent leaves no number behind, and the next one is read");

    // ---- What is set.
    const QByteArray car = "air cabin 21 - -\nair driver - 21 40\nair passenger - 20 -\nair rear - 22 -\n";
    const auto zone = [&](const char* name) {
        for (const auto& one : core->see("hvac")["state"].toObject()["zones"].toArray())
            if (one.toObject()["name"] == name) return one.toObject();
        return QJsonObject();
    };
    const auto done = [&](const QString& what) { return core->ask("call hvac " + what) == R"({"done":true})"; };
    const auto becomes = [&](const char* name, const char* key, const char* phase, double value, int ms = 5000) {
        const bool ok = Rig::wait([&] { return zone(name)[QString(key) + "Phase"] == phase && zone(name)[key].toDouble(-1) == value; }, ms);
        if (!ok) qCritical() << zone(name) << "not" << key << phase << value;
        return ok;
    };
    CHECK(rig.vehicle(car) && Rig::wait([&] { return zone("rear")["set"] == 22; }));
    const auto passenger = zone("passenger");
    CHECK(done(R"(set {"zone":"driver","celsius":23.5})") && zone("driver")["setPhase"] == "asked" && zone("driver")["set"] == 21);
    CHECK(becomes("driver", "set", "confirmed", 23.5) && zone("driver")["fanPhase"] == "none" && zone("passenger") == passenger);
    CHECK(done(R"(fan {"zone":"driver","percent":0})") && becomes("driver", "fan", "confirmed", 0) && zone("driver")["setPhase"] == "confirmed");
    CHECK(done(R"(set {"zone":"driver","celsius":23.5})") && becomes("driver", "set", "confirmed", 23.5));  // it is so already
    std::puts("PASS HV-05 asked before it is answered, confirmed when the vehicle reports it; of that zone and setting alone");

    const auto refused = [&](const QString& what) { return core->ask("call hvac " + what) == R"({"done":false})"; };
    const auto reach = [&](const char* setting, const char* is) { return Rig::wait([&] { return zone("driver")[setting] == is; }); };
    // Kept by the car itself: no, and it is not handed on, so nothing of a request is told.
    CHECK(zone("rear")["setReach"] == "fixed" && zone("driver")["setReach"] == "between");
    CHECK(refused(R"(set {"zone":"rear","celsius":20})") && refused(R"(warmer {"zone":"rear"})") && refused(R"(fan {"zone":"passenger","percent":20})"));
    QTest::qWait(1500);
    CHECK(zone("rear")["setPhase"] == "none" && zone("rear")["set"] == 22 && zone("passenger")["fanPhase"] == "none");
    // It became so since the last look: refused when it is sent. Looked at in between: no at once.
    CHECK(rig.vehicle(car + "gateway refuses\n") && (refused(R"(set {"zone":"driver","celsius":19})") || becomes("driver", "set", "refused", 23.5)) &&
          reach("setReach", "fixed") && reach("fanReach", "fixed") && refused(R"(set {"zone":"driver","celsius":19})"));
    CHECK(rig.vehicle(car) && reach("setReach", "between"));
    CHECK(rig.vehicle(car + "gateway away\n") && (refused(R"(set {"zone":"driver","celsius":19})") || becomes("driver", "set", "refused", 23.5)));
    CHECK(rig.vehicle(car + "gateway silent\n") && reach("setReach", "between") && done(R"(set {"zone":"driver","celsius":19})") && zone("driver")["setPhase"] == "asked");
    CHECK(becomes("driver", "set", "notSeen", 23.5));
    CHECK(rig.vehicle(car) && done(R"(set {"zone":"driver","celsius":19})") && becomes("driver", "set", "confirmed", 19));
    std::puts("PASS HV-06 what this car does not let set, nobody who carries it out, and silence: each says so, and nothing changes");

    CHECK(done(R"(set {"zone":"driver","celsius":20})") && done(R"(set {"zone":"driver","celsius":24})") && becomes("driver", "set", "confirmed", 24));
    QByteArray hand = car;
    CHECK(rig.vehicle(hand.replace("driver - 21 40", "driver - 18 40")) && becomes("driver", "set", "overtaken", 18));  // later
    CHECK(rig.vehicle(hand + "gateway silent\n") && done(R"(set {"zone":"driver","celsius":25})"));
    CHECK(rig.vehicle(hand.replace("driver - 18 40", "driver - 17 40") + "gateway silent\n") && becomes("driver", "set", "overtaken", 17, 2500));  // meanwhile
    QTest::qWait(3500);
    CHECK(zone("driver")["setPhase"] == "overtaken" && zone("passenger")["setPhase"] == "none");
    std::puts("PASS HV-07 of two requests the last one counts; a hand overtakes it, while it is open and after");

    CHECK(rig.vehicle(car) && becomes("driver", "set", "overtaken", 21) && done(R"(set {"zone":"driver","celsius":26.5})") && becomes("driver", "set", "confirmed", 26.5));
    CHECK(done(R"(warmer {"zone":"driver"})") && done(R"(warmer {"zone":"driver"})") && becomes("driver", "set", "confirmed", 28));  // from what was asked
    CHECK(zone("driver")["setReach"] == "highest" && core->ask(R"(call hvac warmer {"zone":"driver"})") == R"({"done":false})");
    CHECK(done(R"(cooler {"zone":"driver"})") && becomes("driver", "set", "confirmed", 27) && zone("driver")["setReach"] == "between");
    CHECK(done(R"(fan {"zone":"driver","percent":0})") && becomes("driver", "fan", "confirmed", 0) && zone("driver")["fanReach"] == "lowest");
    CHECK(zone("passenger")["fanReach"] == "fixed" && zone("cabin")["setReach"] == "fixed");
    std::puts("PASS HV-09 a degree warmer or cooler, from what is asked for already, and no further than its end");

    const auto same = core->see("hvac");
    for (const char* wrong : {R"(set {"zone":"driver","celsius":15.9})", R"(set {"zone":"driver","celsius":28.1})", R"(set {"zone":"boot","celsius":20})",
                              R"(set {"zone":"driver"})", R"(fan {"zone":"driver","percent":101})", R"(fan {"zone":"driver","percent":-1})", R"(off {"zone":"driver"})"})
        CHECK(core->ask(QString("call hvac ") + wrong) == R"({"done":false})");
    CHECK(core->see("hvac") == same);
    std::puts("PASS HV-08 a zone or a value that there is not: no, and nothing changes");

    // INF-T13 (IVX-INF 4.5): "A live climate.setTemperature request ... returns UNAVAILABLE_READ_ONLY or DENIED with zero outbound
    // writes. ... An explicitly selected simulator uses separate identity, endpoint, credentials and visible provenance. A
    // simulated setpoint acknowledgement cannot confirm a measured cabin temperature."
    CHECK(rig.show(hvac, "full"));
    const QByteArray other = "air cabin 21 - -\nair driver - 22 41\nair passenger - 20 -\nair rear - 22 -\n";
    CHECK(rig.vehicle(other + "gateway refuses\n") && becomes("driver", "set", "overtaken", 22) && reach("setReach", "fixed") && reach("fanReach", "fixed"));
    const auto carried = rig.carried();
    const QJsonValue air = core->see("hvac")["state"];
    for (const char* one : {R"(set {"zone":"driver","celsius":23})", R"(fan {"zone":"driver","percent":70})", R"(set {"zone":"passenger","celsius":19})",
                            R"(set {"zone":"rear","celsius":20})", R"(set {"zone":"cabin","celsius":20})"})
        CHECK(refused(one));
    QTest::qWait(1500);
    CHECK(rig.carried() == carried && core->see("hvac")["state"] == air);
    std::puts("PASS INF-T13 run 1: without a token that may set, every setting is refused, zero writes reach the vehicle, nothing changes");
    CHECK(rig.vehicle(other) && reach("setReach", "between"));
    CHECK(done(R"(set {"zone":"driver","celsius":23})") && becomes("driver", "set", "confirmed", 23) && done(R"(set {"zone":"passenger","celsius":19})") &&
          becomes("passenger", "set", "confirmed", 19) && done(R"(fan {"zone":"driver","percent":70})") && becomes("driver", "fan", "confirmed", 70));
    CHECK(refused(R"(set {"zone":"rear","celsius":20})") && refused(R"(fan {"zone":"passenger","percent":30})"));
    CHECK(rig.carried() == carried + 3 && zone("cabin")["celsius"] == 21 && core->see("hvac")["state"].toObject()["standIn"] == true);
    std::puts("PASS INF-T13 run 2: the simulator, by its own token, carries out its three settings and says what it is; the measured cabin stays its own");
    return 0;
}
