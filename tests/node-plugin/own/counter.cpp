// The settings panel that IVI Core makes for every plugin that declares settings, with the
// counter's real process behind it.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& counter = rig.plugin("counter");
    CHECK(rig.start() && rig.show(counter, "settings"));
    auto& core = rig.core;
    const auto value = [&](const char* key) -> QJsonValue {
        const auto all = QJsonDocument::fromJson(core->ask("call counter settings {}").toUtf8()).object()["settings"].toObject();
        return all[key].toObject()["value"];
    };
    CHECK(core->says("counter", "counter.name", "Counter") && value("step") == 1 && value("down") == false);
    CHECK(core->press("counter", "counter.set.step") && Rig::wait([&] { return value("step").toInt() > 10; }));  // somewhere in the slider's middle
    const auto step = value("step");
    CHECK(value("down") == false);
    CHECK(core->press("counter", "counter.set.down") && Rig::wait([&] { return value("down") == true; }) && value("step") == step);
    CHECK(core->press("counter", "counter.set.down") && Rig::wait([&] { return value("down") == false; }));
    std::puts("PASS CO-01 a slider and a switch of the settings panel set one value each, in the process");

    CHECK(rig.show(counter, "full") && core->press("counter", "counter.play") && core->says("counter", "counter.title", QString::number(step.toInt())));
    std::puts("PASS CO-02 what was set there counts in the plugin at once");

    // The two faces of its expanded view: in a third the simple one, from two thirds on the full one, over one state.
    const auto simple = [&] { return core->ask("text counter counter.title") == "nothing"; };
    CHECK(core->ask("room counter third") == "ok" && Rig::wait(simple) && core->ask("grab counter counter-third") == "ok");
    CHECK(core->press("counter", "counter.play") && core->says("counter", "counter.play", QString("Add one to %1").arg(2 * step.toInt())));
    CHECK(core->says("counter", "counter.line", "Counting"));      // the frame is the same one, and has this face's line
    CHECK(core->ask("room counter two_thirds") == "ok" && core->says("counter", "counter.title", QString::number(2 * step.toInt())) && core->ask("grab counter counter-two-thirds") == "ok");
    CHECK(core->ask("room counter whole") == "ok" && !simple() && core->ask("grab counter counter-whole") == "ok");
    CHECK(core->ask("show counter full third") == "ok" && Rig::wait(simple) && core->ask("show counter full two_thirds") == "ok" && Rig::wait([&] { return !simple(); }));
    std::puts("PASS CO-07 a face for each size, the same state in both, and the change of size loses nothing");

    CHECK(rig.show(counter, "settings") && rig.kill(counter));
    CHECK(core->says("counter", "counter.line", "") && value("step") == step);
    CHECK(core->press("counter", "counter.set.down") && Rig::wait([&] { return value("down") == true; }));
    std::puts("PASS CO-03 the panel goes on with the next process");

    // It fails again and again, until the supervisor gives it up: ten ends within five seconds (Processes.h).
    const auto says = [&](bool stopped, int failures) {
        QString last;
        const auto want = QJsonObject{{"stopped", stopped}, {"failures", failures}, {"overMemory", false}};
        if (Rig::wait([&] { return QJsonDocument::fromJson((last = core->ask("process counter")).toUtf8()).object() == want; }, 5000)) return true;
        qCritical() << "process counter:" << last << "not" << want;
        return false;
    };
    const auto fail = [&](int times) {
        for (int i = 0, pid = 0; i < times; ++i) {
            if (!Rig::wait([&] { const int now = Rig::pid(counter); return now && now != pid && (pid = now); }, 3000)) return false;
            ::kill(pid, SIGKILL);
        }
        return Rig::wait([&] { return !Rig::pid(counter); });
    };
    CHECK(says(false, 0));
    QTest::qWait(5100);  // the kill above does not count any more
    CHECK(fail(10) && says(true, 11));
    QTest::qWait(1500);
    CHECK(!Rig::pid(counter) && says(true, 11) && core->ask("process nobody") == "unknown");
    std::puts("PASS CO-04 it fails until the supervisor gives it up: IVI Core knows it, and how often it failed");

    CHECK(core->ask("restart counter") == "ok" && Rig::wait([&] { return Rig::pid(counter); }) && says(false, 0));
    CHECK(rig.available(counter) && value("step") == step);
    CHECK(fail(10) && says(true, 21));
    CHECK(core->ask("restart counter") == "ok" && says(false, 0) && rig.available(counter));
    std::puts("PASS CO-05 started again from IVI Core it is as before, and has all its attempts again");

    CHECK(fail(10) && core->says("counter", "counter.line", "Stopped: it kept failing"));
    CHECK(core->press("counter", "counter.start") && rig.available(counter) && core->says("counter", "counter.line", "") && value("step") == step);
    std::puts("PASS CO-06 its own card says that it was stopped, and a person starts it again there");
    return 0;
}
