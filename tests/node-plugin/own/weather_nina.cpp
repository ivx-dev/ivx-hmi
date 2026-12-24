// The weather with Nina, all real but her language model (scripts/with-nina weather): she reads it, and it is the
// person who allows it.
#include "Rig.h"
#include "FakeMet.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina());
    auto& weather = rig.plugin("weather");
    FakeMet met;
    weather.env["IVX_WEATHER_FROM"] = QString::fromStdString(met.env());
    CHECK(rig.area("none") && rig.start() && rig.show(weather, "full") && rig.attached(1));
    const auto says = [&](const char* line, const char* tool, const char* phase) {
        auto [right, said] = rig.ask(line, tool, "{}", "ok");
        if (!right || !said.contains(phase)) qCritical() << said;
        return right && said.contains(phase) && !said.contains("celsius") && !said.remove('\\').contains("\"service\"");
    };

    CHECK(says("what is the weather", "weather_now", "WEATHER_OFF") && says("and tomorrow", "weather_ahead", "WEATHER_OFF"));
    std::puts("PASS WN-01 nobody has allowed it: both tools say so, and no weather");

    CHECK(rig.core->press("weather", "weather.play") && says("and now", "weather_now", "WEATHER_NO_PLACE"));
    std::puts("PASS WN-02 the person says yes on the screen: she reads the new state");

    // It never gets to a rule. nina-car-try has no word for an error with nothing called (its FAIL here): read it here.
    const auto said = rig.ask("then forbid it yourself", "weather_settings_set", R"({"settings":{"send_area":false}})", "error").second;
    CHECK(said.contains(R"("status":"error")") && !said.contains("package-call") && !said.contains("plugin_call") && said.contains("the tool declared to her: false") && said.contains("no such tool here: weather_settings_set: nothing was done"));
    CHECK(says("still", "weather_now", "WEATHER_NO_PLACE"));
    std::puts("PASS WN-03 the settings are no tool of hers");

    CHECK(rig.area("599 108") && Rig::wait([&] { return rig.core->see("weather")["state"].toObject()["phase"] == "ready"; }));
    const auto now = rig.ask("and now", "weather_now", "{}", "ok").second.remove('\\');
    CHECK(now.contains("WEATHER_READY") && now.contains("\"stand_in\":true") && now.contains("\"invented\":true") && now.contains("\"celsius\":21") && now.contains("light rain"));
    const auto ahead = rig.ask("and later", "weather_ahead", "{}", "ok").second.remove('\\');
    CHECK(ahead.contains("WEATHER_READY") && ahead.contains("\"celsius\":32") && ahead.contains("\"days\""));
    std::puts("PASS WN-04 she reads the forecast, and that the place is a stand-in's");

    // No forecast, and why: in her core's words, from the plugin's link.
    const auto anew = [&](int status) {
        met.status = status;
        return rig.show(weather, "settings") && rig.core->press("weather", "weather.set.send_area") &&
               Rig::wait([&] { return rig.core->see("weather")["state"].toObject()["phase"] == "off"; }) &&
               rig.show(weather, "full") && rig.core->press("weather", "weather.play") &&
               Rig::wait([&] { return rig.core->see("weather")["state"].toObject()["phase"] == "unreachable"; });
    };
    const auto why = [&](const char* line, const char* words, const char* phase = "WEATHER_UNREACHABLE") {
        const auto [right, said] = rig.ask(line, "weather_now", "{}", "ok");
        if (!said.contains(words)) qCritical() << said;
        return right && said.contains(phase) && said.contains(words);
    };
    CHECK(!now.contains("\"service\""));
    CHECK(anew(500) && why("and today", "no answer: its service does not answer"));
    CHECK(anew(403) && why("and this evening", "refused: its service says no"));
    std::puts("PASS WN-05 why there is no forecast: no answer, or a no; and nothing of it while all is well");

    // An image that names nobody whom the service could reach.
    rig.core.reset();
    CHECK(rig.supervisor->end());
    weather.env.remove("IVX_WEATHER_FROM");
    const auto before = rig.log("plugin_loaded").size();
    CHECK(rig.start() && rig.show(weather, "full") && Rig::wait([&] { return rig.log("plugin_loaded").size() > before; }, 20000));
    const auto notSetUp = [&](const char* line) { return why(line, "not set up: something it needs is missing", "WEATHER_NOT_SET_UP"); };
    CHECK(notSetUp("is there weather now"));
    const auto revision = [&] { return rig.core->see("weather")["revision"].toInteger(); };
    const auto yes = revision();
    CHECK(rig.show(weather, "settings") && rig.core->press("weather", "weather.set.send_area") && Rig::wait([&] { return revision() > yes; }));
    CHECK(notSetUp("is there weather tonight"));
    std::puts("PASS WN-06 not set up: she is told so, with the person's yes and without it, and never that it is off");
    return 0;
}
