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

    CHECK(rig.show(counter, "settings") && rig.kill(counter));
    CHECK(core->says("counter", "counter.line", "") && value("step") == step);
    CHECK(core->press("counter", "counter.set.down") && Rig::wait([&] { return value("down") == true; }));
    std::puts("PASS CO-03 the panel goes on with the next process");
    return 0;
}
