// The cabin's air with Nina, all real but her language model (scripts/with-nina hvac): she reads it, and sets
// one zone at a time; what became of it is what the vehicle reports.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina());
    auto& hvac = rig.plugin("hvac");
    CHECK(rig.vehicle("air cabin 21.5 - -\nair driver - 22 0\nair rear - - -\n") && rig.start() && rig.show(hvac, "full") && rig.attached(1));
    // The node's state is the same whoever draws it; the words on the view are this plugin's own, and another Climate in its place has others.
    const bool ours = Rig::wait([&] { return rig.core->ask("text hvac hvac.line") != "nothing"; });
    const auto drawn = [&](const char* part, const char* text) { return !ours || rig.core->says("hvac", part, text, 5000); };
    const auto zones = [&] { return rig.core->see("hvac")["state"].toObject()["zones"].toArray(); };
    CHECK(Rig::wait([&] { return !zones().isEmpty(); }) && drawn("hvac.line", "the car's cabin"));
    const auto now = [&](const char* line) { return rig.read(line, "hvac_now"); };

    const auto air = now("how warm is it in here");
    CHECK(air.contains("\"driver\"") && air.contains("21.5") && air.contains("\"set_celsius\":[22]") && air.contains("\"fan_percent\":[0]") && air.contains("\"stand_in\":true"));
    CHECK(!air.contains("\"rear\"") && air.count("celsius\"") == 2);  // nothing is known of it
    std::puts("PASS HN-01 she reads each zone; a fan that is off is 0, and what is not known is not there");

    CHECK(rig.vehicle("air none\n") && Rig::wait([&] { return zones().isEmpty(); }) && drawn("hvac.line", "no sensor yet"));
    CHECK(!now("and now").contains("celsius\""));
    std::puts("PASS HN-02 the car tells nothing of its air: no old number is hers");

    CHECK(rig.vehicle("air cabin 21 - -\nair driver - 21 40\nair passenger - 20 -\nair rear - 22 -\n"));
    const auto zone = [&](const char* name) {
        for (const auto& one : rig.core->see("hvac")["state"].toObject()["zones"].toArray())
            if (one.toObject()["name"] == name) return one.toObject();
        return QJsonObject();
    };
    CHECK(Rig::wait([&] { return zone("rear")["set"] == 22; }));
    const auto calls = [&] { return rig.log("plugin_call").size(); };
    auto [right, said] = rig.ask("set the driver's side to 22 and a half", "hvac_set", R"({"zone":"driver","celsius":22.5})", "confirmed");
    CHECK(right && zone("driver")["set"] == 22.5 && zone("passenger")["set"] == 20);
    std::tie(right, said) = rig.ask("I'm cold", "hvac_warmer", R"({"zone":"driver"})", "confirmed");
    CHECK(right && zone("driver")["set"] == 23.5);
    std::tie(right, said) = rig.ask("now cooler", "hvac_cooler", R"({"zone":"driver"})", "confirmed");
    CHECK(right && zone("driver")["set"] == 22.5);
    std::tie(right, said) = rig.ask("fan off", "hvac_fan", R"({"zone":"driver","percent":0})", "confirmed");
    CHECK(right && zone("driver")["fan"] == 0);
    std::puts("PASS HN-03 a number, warmer, cooler and the fan: sent, then confirmed by what the vehicle reports");

    const auto made = calls();
    std::tie(right, said) = rig.ask("set the rear to 20", "hvac_set", R"({"zone":"rear","celsius":20})", "refused");
    CHECK(right && said.contains("do not try another way") && calls() == made);
    std::puts("PASS HN-04 what the car keeps itself is refused before anything is sent");

    // This plugin has no signal for them: each is known to her, refused before anything is sent, and no fan moves in its place.
    const QJsonValue fan = zone("driver")["fan"];
    for (const auto& [words, tool, args] : {std::tuple{"air to the windscreen", "hvac_air_flow", R"({"zone":"driver","air_flow":"HVAC_TO_WINDSCREEN"})"},
                                            {"recirculate", "hvac_recirculation", R"({"zone":"cabin","on":true})"},
                                            {"defrost the windscreen", "hvac_front_defroster", R"({"zone":"cabin","on":true})"},
                                            {"heat the rear window", "hvac_rear_defroster", R"({"zone":"cabin","on":true})"},
                                            {"climate off", "hvac_power", R"({"zone":"cabin","on":false})"},
                                            {"climate on automatic", "hvac_automatic", R"({"zone":"cabin","on":true})"},
                                            {"sync", "hvac_sync", R"({"zone":"cabin","on":true})"},
                                            {"max defrost", "hvac_max_defrost", R"({"zone":"cabin","on":true})"}}) {
        std::tie(right, said) = rig.ask(words, tool, args, "refused");
        CHECK(right && said.contains("cannot be changed from here"));
    }
    CHECK(calls() == made && zone("driver")["fan"] == fan);
    std::puts("PASS HN-06 air flow and the cabin's switches: refused where the car has none of them to set, and nothing else is moved");

    // HMI-T25: "Service state changes externally": "All modalities converge on authoritative state". A hand at the car's own
    // knob, after what she had set: the open page, the card, her word for it, and what "warmer" starts from.
    CHECK(rig.vehicle("air cabin 21 - -\nair driver - 26 60\nair passenger - 18 -\nair rear - 22 -\n"));
    CHECK(Rig::wait([&] { return zone("driver")["set"] == 26 && zone("passenger")["set"] == 18; }) && drawn("hvac.zones.driver", "driver|set 26.0°|fan 60 %"));
    const auto known = now("and what is it set to now");
    CHECK(known.contains("\"set_celsius\":[26]") && known.contains("\"set_celsius\":[18]") && known.contains("\"fan_percent\":[60]") && !known.contains("22.5"));
    CHECK(rig.show(hvac, "card") && drawn("hvac.numbers", "26.0°|18.0°"));
    std::tie(right, said) = rig.ask("a bit warmer", "hvac_warmer", R"({"zone":"driver"})", "confirmed");
    CHECK(right && zone("driver")["set"] == 27 && drawn("hvac.numbers", "27.0°|18.0°"));
    std::puts("PASS HMI-T25 the car changes it by itself: the page, the card and Nina all have the new value, and the next deed starts from it");

    CHECK(rig.vehicle("air driver - 19 40\ngateway silent\n") && Rig::wait([&] { return zone("driver")["set"] == 19; }));
    std::tie(right, said) = rig.ask("set the driver's side to 25", "hvac_set", R"({"zone":"driver","celsius":25})", "unknown");
    CHECK(right && zone("driver")["set"] == 19 && said.contains("cannot be seen"));
    std::puts("PASS HN-05 the vehicle says nothing: not known, and not said to be done");
    return 0;
}
