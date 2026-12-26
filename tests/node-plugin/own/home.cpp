// Home with every plugin's card, in the owner's order (system-ui/HomeColumn.h), as wide as it is beside Nina's panel.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.start());
    auto& core = *rig.core;
    QStringList order, places;
    CHECK(Rig::wait([&] {
        places = core.ask("home 890").split('|');
        order.clear();
        for (const auto& one : places) order << one.split(' ')[0];
        return order.size() == 8;
    }));
    CHECK(order == QStringList({"weather", "web-radio", "hvac", "agenda", "timers", "feeds", "videos", "narration"}));
    CHECK(core.says("hvac", "hvac.numbers", "21.5°|22.0°") && core.says("videos", "videos.line", "none is set up in this car"));
    Rig::wait([] { return false; }, 5000);  // the grounds, and what the pages say
    places = core.ask("home 890").split('|');
    std::printf("%s\n", qPrintable(places.join('\n')));
    CHECK(core.ask("grab weather home") == "ok");
    const auto high = [&](int i) { return places[i].split(' ')[2].toDouble(); };
    CHECK(high(0) < 70 && high(1) < 90 && high(1) == high(2) && high(3) == high(4) && high(5) == high(6));
    std::puts("PASS HO-01 the weather's line, radio and climate, agenda and timers, news and videos, then the others");

    // Where one card ends: each has the same thin frame, as large as it is, and no picture of its own.
    for (const auto& one : places) {
        const auto name = one.split(' ')[0];
        CHECK(core.ask("place " + name + " " + name + ".edge").startsWith("0,0,") && core.ask("tall " + name + " " + name + ".edge") == core.ask("tall " + name + " " + name + ".head"));
        CHECK(core.ask("tall " + name + " " + name + ".scene.0") == "nothing");
    }
    std::puts("PASS HO-04 a small card on Home has a frame in place of its picture");
    CHECK(core.ask("font hvac hvac.numbers") == "Roboto Flex 600" && core.ask("font weather weather.line") == "Roboto Flex 600|Roboto Flex 400");
    std::puts("PASS HO-05 the words are drawn in the car's typeface, a number and a name in 600, a line in 400");

    CHECK(core.ask("press web-radio web-radio.play") == "ok" && Rig::wait([&] { return core.ask("text web-radio web-radio.line") != "ask for a station"; }));
    std::printf("the radio says: %s\n", qPrintable(core.ask("text web-radio web-radio.line")));
    std::puts("PASS HO-02 the radio's button is over its card");

    // A film is on in its collapsed card (nobody answers for YouTube here): its row is as high, and the others keep theirs.
    qputenv("IVX_PAGES_ADDRESS", "https://car.example/");
    CHECK(rig.startCore() && Rig::wait([&] { return rig.core->ask("home 890").split('|').size() == 8; }) && rig.core->ask("parked yes") == "ok");
    CHECK(Rig::wait([&] { return rig.core->ask("press videos videos.act") == "ok"; }) && Rig::wait([&] { return rig.core->ask("tall videos page") == "200"; }));
    places = rig.core->ask("home 890").split('|');
    Rig::wait([] { return false; }, 5000);
    CHECK(rig.core->ask("grab videos home-film") == "ok");
    std::printf("%s\n", qPrintable(places.join('\n')));
    CHECK(high(6) > 240 && high(6) < 280 && high(5) == high(6) && high(3) < 90 && high(7) < 90);
    std::puts("PASS HO-03 a film is on in its card: its row is higher, no other");
    CHECK(rig.supervisor->end());
    return 0;
}
