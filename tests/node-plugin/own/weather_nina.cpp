// The weather with Nina, all real but her language model (scripts/with-nina weather): she reads it, and it is the
// person who allows it.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina());
    auto& weather = rig.plugin("weather");
    CHECK(rig.area("none") && rig.start() && rig.show(weather, "full") && rig.attached(1));
    const auto says = [&](const char* line, const char* tool, const char* phase) {
        const auto [right, said] = rig.ask(line, tool, "{}", "ok");
        if (!right || !said.contains(phase)) qCritical() << said;
        return right && said.contains(phase) && !said.contains("celsius");
    };

    CHECK(says("what is the weather", "weather_now", "WEATHER_OFF") && says("and tomorrow", "weather_ahead", "WEATHER_OFF"));
    std::puts("PASS WN-01 nobody has allowed it: both tools say so, and no weather");

    CHECK(rig.core->press("weather", "weather.play") && says("and now", "weather_now", "WEATHER_NO_PLACE"));
    std::puts("PASS WN-02 the person says yes on the screen: she reads the new state");

    // It never gets to a rule, so what counts is what is said of it.
    const auto said = rig.ask("then forbid it yourself", "weather_settings_set", R"({"settings":{"send_area":false}})", "refused").second;
    CHECK(said.contains("the tool declared to her: false") && said.contains("no such tool here: weather_settings_set: nothing was done"));
    CHECK(says("still", "weather_now", "WEATHER_NO_PLACE"));
    std::puts("PASS WN-03 the settings are no tool of hers");

    CHECK(rig.area("599 108") && Rig::wait([&] { return rig.core->see("weather")["state"].toObject()["phase"] == "loading"; }));
    const auto now = rig.ask("and now", "weather_now", "{}", "ok").second;
    CHECK(now.contains("WEATHER_LOADING") && now.contains("stand_in\\\":true"));
    std::puts("PASS WN-04 the place is a stand-in's, and she is told");
    return 0;
}
