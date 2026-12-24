// A deed that is judged, with real processes (scripts/with-nina test_air): in her core is nina-car's stand-in judge, the
// steward, to whom the driver's air is the driver's and the rear's is whoever's sits there. Who sits where is what the
// vehicle's stand-in says. Only her language model is not real.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina() && rig.vehicle("seat rear_seat empty\n"));
    auto& air = rig.plugin("test-air");
    CHECK(rig.start() && rig.show(air, "full") && rig.attached(1) && rig.wait([&] { return rig.vehiclePid() != 0; }));
    if (rig.driven()) return 0;
    const auto zone = [&](int at) { return rig.core->see("test-air")["state"].toObject()["zones"].toArray()[at].toObject()["set"].toInt(); };
    const auto calls = [&] { return rig.log("plugin_call").size(); };
    // She asks who sits where by herself, now and then.
    const auto seat = [&](const char* how) { return rig.vehicle(QByteArray("seat rear_seat ") + how + "\n") && (QTest::qWait(2500), true); };
    // Set to this many degrees: done, by one call of the plugin.
    const auto goesOn = [&](const char* name, int at, int celsius) {
        const auto made = calls();
        const auto [right, said] = rig.ask(QString("make it %1 degrees for the %2").arg(celsius).arg(name), "air_set",
                                           QString(R"({"zone":"%1","celsius":%2})").arg(name).arg(celsius), "confirmed");
        return right && calls() == made + 1 && zone(at) == celsius;
    };
    // Not set, and the plugin not asked; she is told why in these words.
    const auto ends = [&](const char* name, int at, const char* why) {
        const auto made = calls();
        const int was = zone(at);
        const auto [right, said] = rig.ask(QString("make it 27 degrees for the %1").arg(name), "air_set",
                                           QString(R"({"zone":"%1","celsius":27})").arg(name), "refused");
        return right && said.contains(why) && calls() == made && zone(at) == was;
    };
    constexpr auto Theirs = "theirs to set", Silent = "did not answer";

    const auto judges = rig.log("judge");
    if (judges.size() != 1 || !judges[0].contains(R"("taken":true)")) qCritical() << judges;
    CHECK(judges.size() == 1 && judges[0].contains("steward") && judges[0].contains(R"("taken":true)"));
    std::puts("PASS TJ-01 her core has the judge before the plugin attaches");

    CHECK(goesOn("driver", 0, 23) && ends("rear", 2, Silent));
    std::puts("PASS TJ-02 nobody in the rear: the driver's own is set; the rear's judge has no answer, and nothing is done");

    CHECK(seat("taken") && ends("rear", 2, Theirs));
    std::puts("PASS TJ-03 somebody in the rear: theirs to set, the plugin is not asked");
    CHECK(goesOn("driver", 0, 24));
    std::puts("PASS TJ-04 and the driver's own is set all the same");

    CHECK(seat("unknown") && ends("rear", 2, Silent) && goesOn("driver", 0, 22));
    std::puts("PASS TJ-05 not known who sits there: as nobody, never as a seat that is free to decide for");

    // The observer is killed, and the supervisor held, or another would be there at once.
    CHECK(seat("taken") && ends("rear", 2, Theirs));
    const int observer = rig.vehiclePid(), over = rig.supervisor->process.processId();
    CHECK(observer && ::kill(over, SIGSTOP) == 0 && ::kill(observer, SIGKILL) == 0);
    QTest::qWait(4500);  // what she knew is old after 3 s
    const bool shut = ends("rear", 2, Silent), own = goesOn("driver", 0, 25);
    CHECK(::kill(over, SIGCONT) == 0 && shut && own);
    std::puts("PASS TJ-06 the observer is gone: what it said last does not count, and the driver's own is set");
    CHECK(rig.wait([&] { return rig.vehiclePid() && rig.vehiclePid() != observer; }, 15000));
    QTest::qWait(2500);
    CHECK(ends("rear", 2, Theirs));
    std::puts("PASS TJ-07 another observer: known again, by itself");

    // Presence is not written down beside what the judging itself tells (ivx-controller, s-6cc9d47a).
    const auto read = rig.log("package-readings") + rig.log("car_readings");
    CHECK(read.size() >= 2);
    for (const auto& row : read) CHECK(!row.contains("present") && !row.contains("rear_seat") && !row.contains("taken"));
    std::puts("PASS TJ-08 her log's rows of what the judge asked have no seat in them");
    CHECK(rig.supervisor->end());
    return 0;
}
