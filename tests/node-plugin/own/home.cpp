// Home with every plugin's card, in the owner's order (system-ui/HomeColumn.h), as wide as it is beside Nina's panel.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.start());
    auto& core = *rig.core;
    QStringList order, places;
    CHECK(Rig::wait([&] {
        places = core.ask("home 940").split('|');
        order.clear();
        for (const auto& one : places) order << one.split(' ')[0];
        return order.size() == 5;
    }));
    // Timers have no card of their own: their page is Agenda's view (IVX-HMI-BAR).
    CHECK(order == QStringList({"web-radio", "agenda", "feeds", "videos", "narration"}));
    CHECK(core.says("videos", "videos.line", "none is set up in this car"));
    Rig::wait([] { return false; }, 5000);  // the grounds, and what the pages say
    places = core.ask("home 940").split('|');
    std::printf("%s\n", qPrintable(places.join('\n')));
    CHECK(core.ask("grab web-radio home") == "ok");
    const auto high = [&](int i) { return places[i].split(' ')[2].toDouble(); };
    CHECK(high(0) == high(1) && high(2) == high(3) && places[4].split(' ')[1].toDouble() > places[3].split(' ')[1].toDouble());
    std::puts("PASS HO-01 two to a row: radio and agenda, news and videos, and narration");

    // Where one card ends: each has the same thin frame, as large as it is, and no picture of its own.
    for (const auto& one : places) {
        const auto name = one.split(' ')[0];
        CHECK(core.ask("place " + name + " " + name + ".edge").startsWith("0,0,") && core.ask("tall " + name + " " + name + ".edge") == core.ask("tall " + name + " " + name + ".head"));
        CHECK(core.ask("tall " + name + " " + name + ".scene.0") == "nothing");
    }
    std::puts("PASS HO-04 a small card on Home has a frame in place of its picture");
    for (const auto& one : places) {
        const auto name = one.split(' ')[0];
        const auto drawn = core.ask("font " + name + " " + name + ".line");
        std::printf("%s: %s\n", qPrintable(name), qPrintable(drawn));
        CHECK(drawn == "Roboto Flex 600|Roboto Flex 400");
    }
    std::puts("PASS HO-05 the words are drawn in the car's typeface, a number and a name in 600, a line in 400");

    CHECK(core.ask("press web-radio web-radio.play") == "ok" && Rig::wait([&] { return core.ask("text web-radio web-radio.line") != "ask for a station"; }));
    std::printf("the radio says: %s\n", qPrintable(core.ask("text web-radio web-radio.line")));
    std::puts("PASS HO-02 the radio's button is over its card");

    // A film is on in its collapsed card (nobody answers for YouTube here): its row is as high, and the others keep theirs.
    qputenv("IVX_PAGES_ADDRESS", "https://car.example/");
    CHECK(rig.startCore() && Rig::wait([&] { return rig.core->ask("home 940").split('|').size() == 5; }) && rig.core->ask("parked yes") == "ok");
    CHECK(Rig::wait([&] { return rig.core->ask("press videos videos.act") == "ok"; }) && Rig::wait([&] { return rig.core->ask("tall videos page") == "200"; }));
    places = rig.core->ask("home 940").split('|');
    Rig::wait([] { return false; }, 5000);
    CHECK(rig.core->ask("grab videos home-film") == "ok");
    std::printf("%s\n", qPrintable(places.join('\n')));
    CHECK(high(3) > 240 && high(3) < 280 && high(3) == high(2) && high(0) < 90 && high(4) < high(3));
    std::puts("PASS HO-03 a film is on in its card: its row is higher, no other");
    CHECK(rig.supervisor->end());
    return 0;
}
