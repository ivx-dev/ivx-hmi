// The left pane's host over the rules: 20.11a by the clock, scene by scene, then in random walks.
//   pane_host_test IMAGE
#include "Pane.h"

#include <cstdio>
#include <random>

using namespace ivx::experience;

static int bad = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { ++bad; std::fprintf(stderr, "FAIL line %d: %s; shown %s %d %s\n", __LINE__, #__VA_ARGS__, t.pane.answer().feature.c_str(), t.pane.answer().size, t.pane.answer().why.c_str()); } } while (0)

struct Table {
    double time = 100;
    std::vector<PaneAnswer> said;
    Pane pane;
    std::vector<PaneApp> apps{{"videos", false, true, false, true, 2}, {"web-radio", false, false, true, true, 2}, {"navigation", true, false, false, true, 1}};
    explicit Table(const char* rules) : pane(rules, [this](const PaneAnswer& a) { said.push_back(a); }, [this] { return time; }) {
        pane.apps(apps);
        pane.car(Car::Parked);
    }
    bool asks(const std::string& who) { return pane.ask(who) == Pane::Where::Pane; }
    void pass(int seconds) { while (seconds--) ++time, pane.tick(); }
    bool shows(const std::string& feature, int size) const { return pane.answer().feature == feature && pane.answer().size == size; }
};

int main(int argc, char** argv) try {
    if (argc < 2) return 2;
    {   // Opened, larger, smaller, folded, its tab, the cross; every one at once.
        Table t(argv[1]);
        CHECK(t.said.empty() && t.shows("", 0));
        CHECK(t.asks("web-radio") && t.shows("web-radio", 1));
        CHECK(!t.asks("nobody") && t.pane.step(1) && t.shows("web-radio", 2) && !t.pane.step(1));
        CHECK(t.pane.step(-1) && t.pane.step(-1) && t.shows("web-radio", 0) && !t.pane.step(-1));
        t.pass(60);
        CHECK(t.shows("web-radio", 0));  // it stays folded
        CHECK(t.asks("web-radio") && t.shows("web-radio", 1) && t.pane.hide() && t.shows("web-radio", 0));
        CHECK(t.pane.close() && t.shows("", 0) && !t.pane.close() && !t.pane.step(1));
        for (const auto& a : t.said) CHECK(!a.now);
        std::puts("PASS PH-01 opened, a step at a time, folded, its tab, closed");
    }
    {   // One that opens with all that is free (reach: full) and is moved to the left by the person's hand.
        Table t(argv[1]);
        t.apps.push_back({"climate", false, false, false, true, 0});
        t.pane.apps(t.apps);
        const auto opens = [&] { t.pane.opened("climate"), t.pane.middle("climate", {"climate"}); };
        const auto put = [&] { return t.pane.put("climate"); };
        opens();
        CHECK(t.shows("", 0) && put() == Pane::Where::Pane && t.shows("climate", 1));
        t.pane.middle("", {});  // it left the middle for it
        CHECK(t.shows("climate", 1) && t.pane.step(-1) && t.shows("climate", 0) && t.asks("climate") && t.shows("climate", 1));
        CHECK(t.asks("web-radio") && t.shows("web-radio", 1) && t.said.back().middle == "climate" && t.pane.close());
        CHECK(t.shows("climate", 1) && t.pane.close() && t.shows("", 0));
        // The radio made room for it: moved to the left it asks for no room any more, and the radio is there again beside it.
        t.asks("web-radio");
        opens();
        CHECK(t.shows("web-radio", 0) && put() == Pane::Where::Middle && t.shows("web-radio", 1));
        t.pass(20);
        CHECK(t.shows("web-radio", 1) && t.pane.step(-1) && t.shows("climate", 1));  // put away: it waited
        t.pane.middle("", {}), t.pane.close(), t.pane.close();
        t.asks("navigation");
        opens();
        CHECK(t.shows("navigation", 1) && put() == Pane::Where::Middle && t.shows("navigation", 1));
        std::puts("PASS PH-15 moved to the left by hand: it has the free pane, and takes it from none with a priority");
    }
    {   // (a) a card in the middle, and the clock.
        Table t(argv[1]);
        t.pane.ask("navigation"), t.pane.step(1);
        t.pass(11);
        t.pane.middle("weather", {"weather"});
        CHECK(t.shows("navigation", 1) && t.pane.answer().why == "attention");
        t.pass(9);
        CHECK(t.shows("navigation", 1));
        t.pane.turned();  // the card is touched: its time begins anew
        t.pass(9);
        CHECK(t.shows("navigation", 1));
        t.pass(1);
        CHECK(t.shows("navigation", 2));  // the card stays open underneath
        t.pane.middle("news", {"news", "weather"});
        CHECK(t.shows("navigation", 1));
        t.pane.middle("", {"weather"});  // closed: at once
        CHECK(t.shows("navigation", 2));
        t.pane.middle("weather", {"weather"});
        t.pane.middle("", {"weather"});  // put away: they are at Home
        CHECK(t.shows("navigation", 1));
        t.pass(10);
        CHECK(t.shows("navigation", 2));
        std::puts("PASS PH-02 a card in the middle holds it, until it is closed or not touched for ten seconds");
    }
    {   // (4) after a step it does not come back by itself for the same time. A card of theirs has its place at once.
        Table t(argv[1]);
        t.pane.ask("web-radio"), t.pane.step(1);
        t.pass(3);
        t.pane.middle("weather", {"weather"});
        CHECK(t.shows("web-radio", 1) && t.pane.answer().why == "attention" && !t.pane.answer().now);  // a finger holds it, no clock
        t.pane.middle("", {});  // closed
        t.pass(6);
        CHECK(t.shows("web-radio", 1));
        t.pass(1);
        CHECK(t.shows("web-radio", 2));
        std::puts("PASS PH-03 a card has its place at once, and the pane comes back no sooner than ten seconds after a step");
    }
    {   // Navigation made smaller is a wish and stays (20.11e); "not now" is its fold button alone.
        Table t(argv[1]);
        t.pane.ask("navigation"), t.pane.step(1);
        CHECK(t.pane.step(-1) && t.shows("navigation", 1) && !t.pane.step(-1));
        t.pass(60);
        CHECK(t.shows("navigation", 1));
        CHECK(t.pane.step(1) && t.shows("navigation", 2) && t.pane.hide() && t.shows("navigation", 0) && t.pane.answer().why == "not_now");
        t.pass(9);
        CHECK(t.shows("navigation", 0) && t.pane.ask("web-radio") == Pane::Where::Middle);  // the left is navigation's all the same
        t.pass(10);
        CHECK(t.shows("navigation", 2));
        t.pane.hide();
        CHECK(t.asks("navigation") && t.shows("navigation", 1));  // the button was a turn to the middle: beside it, for these seconds
        t.pass(10);
        CHECK(t.shows("navigation", 2));
        std::puts("PASS PH-04 navigation made smaller stays so, folded away it comes back, and no swipe takes it off the screen");
    }
    {   // (b) the car: at once, also right after a step; back by itself.
        Table t(argv[1]);
        t.pane.ask("videos"), t.pane.step(1);
        t.said.clear();
        t.pane.car(Car::Driving);
        CHECK(t.shows("videos", 0) && t.said.size() == 1 && t.said[0].now && t.said[0].why == "barred");
        CHECK(!t.pane.step(1));
        t.pane.car(Car::Unknown);
        t.pass(30);
        CHECK(t.shows("videos", 0) && t.said.size() == 1);
        t.pane.car(Car::Parked);
        CHECK(t.shows("videos", 2) && !t.said.back().now);
        // Folded by the person, perhaps under a finger still: the bar is said again, as one that does not wait.
        t.pane.hide();
        t.said.clear();
        t.pane.car(Car::Ready);
        CHECK(t.said.size() == 1 && t.said[0].now && t.said[0].size == 0);
        t.pane.car(Car::Parked);
        t.pass(30);
        CHECK(t.shows("videos", 0));
        std::puts("PASS PH-05 a film is folded away at once when the car moves, and is as it was when it stands");
    }
    {   // In the middle too: to its card on Home at once, and up again when the car stands, but for who turned to something else.
        Table t(argv[1]);
        const auto film = [&] { return t.pane.ask("videos") == Pane::Where::Middle && (t.pane.middle("videos", {"videos"}), true); };
        t.asks("navigation");
        CHECK(film());
        t.said.clear();
        t.pane.car(Car::Driving);
        CHECK(t.said.size() == 1 && t.said[0].away == "videos" && t.said[0].now && t.said[0].middle.empty() && t.shows("navigation", 1));
        t.pane.middle("", {"videos"}), t.pass(700);
        t.pane.middle("", {});  // its sign on Home was there long enough
        t.said.clear();
        t.pane.car(Car::Ready);
        CHECK(t.said.empty());
        t.pane.car(Car::Parked);
        CHECK(t.pane.answer().middle == "videos" && t.shows("navigation", 1));
        t.pane.middle("videos", {"videos"});
        t.pane.car(Car::Driving), t.pane.middle("", {"videos"}), t.pane.middle("weather", {"videos", "weather"});
        t.said.clear();
        t.pane.car(Car::Parked);
        for (const auto& a : t.said) CHECK(a.middle.empty());
        // The dial goes through the cards while the car drives: it is no way to a film.
        t.pane.car(Car::Driving), t.said.clear();
        t.pane.middle("videos", {"videos", "weather"});
        CHECK(!t.said.empty() && t.said.back().away == "videos");
        std::puts("PASS PH-05b a film in the middle goes to its card when the car moves, and is up again when it stands");
    }
    {   // A turn that cannot wait: navigation that was folded away for now is there at once, as it was.
        Table t(argv[1]);
        t.asks("navigation"), t.pane.step(1), t.pane.hide();
        t.said.clear();
        t.pane.urgent("web-radio"), t.pane.urgent("");
        CHECK(t.said.empty() && t.shows("navigation", 0));
        t.pane.urgent("navigation");
        CHECK(t.shows("navigation", 1) && t.said.size() == 1);
        t.pane.urgent("navigation");
        CHECK(t.said.size() == 1);
        t.pass(10);
        CHECK(t.shows("navigation", 2));
        t.pane.middle("weather", {"weather"}), t.pane.hide(), t.pane.urgent("navigation");
        CHECK(t.shows("navigation", 1) && t.pane.answer().why == "attention");
        t.pane.close(), t.asks("web-radio"), t.pane.hide(), t.pane.urgent("web-radio");
        CHECK(t.shows("web-radio", 0));  // put away, not "not now"
        std::puts("PASS PH-04b a turn that cannot wait ends 'not now' at once, and nothing else");
    }
    {   // A call: at once, no clock ends it, and no step.
        Table t(argv[1]);
        t.pane.ask("web-radio"), t.pane.step(1);
        t.pane.call(true);
        CHECK(t.shows("web-radio", 1) && t.said.back().now && !t.pane.step(1));
        t.pass(60);
        CHECK(t.shows("web-radio", 1));
        t.pane.call(false);
        CHECK(t.shows("web-radio", 2));
        std::puts("PASS PH-06 a call holds it beside the middle while it lasts");
    }
    {   // Who has it.
        Table t(argv[1]);
        CHECK(t.pane.claim("web-radio") == Pane::Where::Pane && t.shows("web-radio", 1));
        CHECK(t.pane.claim("videos") == Pane::Where::Middle && t.shows("web-radio", 1));
        CHECK(t.pane.claim("web-radio") == Pane::Where::Pane && t.pane.claim("nobody") == Pane::Where::Denied);
        CHECK(t.pane.ask("videos") == Pane::Where::Middle && t.shows("web-radio", 1));  // nor does the person's
        t.pane.close();
        CHECK(t.asks("videos") && t.shows("videos", 1));
        t.apps[0].able = false;
        t.pane.apps(t.apps);
        CHECK(t.shows("", 0) && !t.asks("videos") && t.pane.claim("videos") == Pane::Where::Denied);
        t.apps[0].able = true;
        t.pane.apps(t.apps);
        CHECK(t.asks("videos") && t.shows("videos", 1));
        t.apps.erase(t.apps.begin());
        t.pane.apps(t.apps);
        CHECK(t.shows("", 0) && !t.asks("videos") && t.asks("web-radio"));
        // Her tool of navigation: it has the left, and the radio goes on in the middle; the other way round it is a card.
        t.apps.push_back({"navigation", true, false, false, true, 1});
        t.pane.apps(t.apps);
        CHECK(t.shows("web-radio", 1) && t.pane.claim("navigation") == Pane::Where::Pane && t.shows("navigation", 1) && t.pane.answer().middle == "web-radio");
        CHECK(t.pane.claim("web-radio") == Pane::Where::Middle && t.shows("navigation", 1));
        t.pane.close();
        CHECK(t.shows("web-radio", 1) && t.pane.hide() && t.pane.claim("navigation") == Pane::Where::Pane && t.pane.answer().middle.empty());
        t.pane.close();
        CHECK(t.asks("web-radio"));
        // Nina's card in the middle is no matter of the pane's: its application goes, and nothing here is left open.
        t.apps = {{"web-radio", false, false, true, true, 2}, {"weather-pane"}};
        t.pane.apps(t.apps);
        CHECK(t.pane.claim("weather-pane") == Pane::Where::Middle);
        t.apps.pop_back();
        t.pane.apps(t.apps);
        CHECK(t.shows("web-radio", 1));
        std::puts("PASS PH-07 the pane is whose it is until it is free; one that is gone leaves it");
    }
    {   // The tips (20.11c): who opens where, and what makes room for it.
        Table t(argv[1]);
        using W = Pane::Where;
        // `full`, over a radio: it is folded away, however long, and back when the view is gone.
        t.asks("web-radio");
        t.pane.opened("weather"), t.pane.middle("weather", {"weather"});
        CHECK(t.shows("web-radio", 0) && t.pane.answer().why == "room" && !t.pane.answer().now);
        t.pane.turned(), t.pass(60), t.pane.opened("cabin"), t.pane.middle("cabin", {"cabin", "weather"}), t.pass(60);
        CHECK(t.shows("web-radio", 0));
        t.pane.middle("", {"cabin", "weather"});  // Home, and the views are glyphs
        CHECK(t.shows("web-radio", 1));
        // Its tab calls it back beside the view, and it stays there.
        t.pane.opened("weather"), t.pane.middle("weather", {"weather"});
        CHECK(t.asks("web-radio") && t.shows("web-radio", 1));
        t.pane.turned(), t.pass(60);
        CHECK(t.shows("web-radio", 1) && t.pane.step(1) && t.shows("web-radio", 2) && t.pane.step(-1));
        t.pane.middle("", {});
        // What is up already is asked for again, and the radio came after it: now it makes room.
        t.pane.opened("weather"), t.pane.middle("weather", {"weather"}), t.pane.close();
        CHECK(t.asks("web-radio") && t.shows("web-radio", 1));
        t.pane.turned();  // a touch of it says nothing of the room
        CHECK(t.shows("web-radio", 1));
        t.pane.turned(true);
        CHECK(t.shows("web-radio", 0) && t.pane.answer().why == "room");
        t.pass(60);
        CHECK(t.shows("web-radio", 0));
        t.pane.middle("", {});
        CHECK(t.shows("web-radio", 1));
        // A view that never comes up holds nothing.
        t.pane.opened("weather");
        CHECK(t.shows("web-radio", 0));
        t.pass(11);
        CHECK(t.shows("web-radio", 1));
        // A radio that is folded away for a view has the left all the same: the film waits in the middle.
        t.pane.opened("weather"), t.pane.middle("weather", {"weather"});
        CHECK(t.pane.ask("videos") == W::Middle);
        t.pane.middle("videos", {"videos", "weather"});
        CHECK(t.pane.answer().feature == "web-radio");
        t.pass(11);
        CHECK(t.shows("web-radio", 1));  // no view is up that would like it all
        // The radio is closed: the film, which waited, is on the left by itself.
        t.pane.close();
        CHECK(t.shows("videos", 1));
        t.pane.middle("", {"weather"}), t.pane.middle("", {});
        // One that waited and was closed in the middle comes no more.
        CHECK(t.pane.ask("web-radio") == W::Middle);
        t.pane.middle("web-radio", {"web-radio"}), t.pane.middle("", {}), t.pane.close();
        t.pass(20);
        CHECK(t.shows("", 0) && t.asks("videos"));
        // Over a film and over navigation: they stay, one step smaller, and have their width again ten seconds after the last touch.
        for (const char* who : {"videos", "navigation"}) {
            t.pane.close();
            CHECK(t.asks(who) && t.pane.step(1));
            t.pass(11);
            t.pane.opened("weather"), t.pane.middle("weather", {"weather"});
            CHECK(t.shows(who, 1) && t.pane.answer().why == "attention");
            t.pass(6), t.pane.turned(), t.pass(9);
            CHECK(t.shows(who, 1));
            t.pass(1);
            CHECK(t.shows(who, 2));  // the view stays open underneath
            t.pane.middle("", {});
            t.pane.opened("weather"), t.pane.middle("weather", {"weather"});
            CHECK(t.shows(who, 1));
            t.pane.middle("", {});  // closed: at once
            CHECK(t.shows(who, 2));
            // `left`, while it is there: in the middle.
            CHECK(t.pane.ask("web-radio") == W::Middle && t.shows(who, 1));
            t.pane.middle("web-radio", {"web-radio"});
            t.pass(9);
            CHECK(t.shows(who, 1));
            t.pass(1);
            CHECK(t.shows(who, 2));
            t.pane.middle("", {});
        }
        // Navigation has the left before a film, which goes on in the middle; a film before nobody.
        t.pane.close();
        CHECK(t.asks("videos") && t.asks("navigation") && t.shows("navigation", 1) && t.pane.answer().middle == "videos");
        CHECK(t.pane.ask("videos") == W::Middle && t.shows("navigation", 1) && t.pane.answer().feature == "navigation");
        t.pane.middle("videos", {"videos"});
        t.pane.close();  // the route is driven
        CHECK(t.shows("videos", 1));
        // The car moves: the radio has the left meanwhile; the car stands, and the film finds it taken.
        t.pane.middle("", {}), t.pane.car(Car::Driving);
        CHECK(t.shows("videos", 0) && t.pane.ask("videos") == W::Denied && t.asks("web-radio") && t.shows("web-radio", 1));
        t.pane.car(Car::Parked);
        CHECK(t.shows("web-radio", 1));
        // Both waited before the car moved: all is again as it was.
        t.pane.close();
        CHECK(t.shows("videos", 1) && t.pane.ask("web-radio") == W::Middle);
        t.pane.middle("web-radio", {"web-radio"}), t.pane.middle("", {"web-radio"});
        t.pane.car(Car::Driving);
        CHECK(t.shows("web-radio", 1));
        t.pane.car(Car::Parked);
        CHECK(t.shows("videos", 1) && t.pane.answer().middle.empty());
        std::puts("PASS PH-09 the tips: a radio makes room and comes back, a film and navigation stay, navigation is on the left");
    }
    {   // Any order of all of it, against what always holds.
        Table t(argv[1]);
        std::mt19937 random(20);
        Car car = Car::Parked;
        bool call = false;
        double stepped = -1000;
        for (int i = 0; i < 20000 && !bad; ++i) {
            const auto before = t.pane.answer();
            const size_t count = t.said.size();
            bool person = false, gone = false;
            switch (const auto what = random() % 15) {
            case 0: person = t.asks(t.apps[random() % 3].id); break;
            case 1: case 2: person = t.pane.step(1); break;
            case 3: person = t.pane.step(-1); break;
            case 4: person = random() % 4 == 0 && t.pane.hide(); break;
            case 5: gone = random() % 6 == 0 && t.pane.close(); break;
            case 6: t.pane.turned(); break;
            case 7: t.pane.middle("weather", {"weather"}); break;
            case 8: t.pane.middle("", random() % 2 ? std::vector<std::string>{"weather"} : std::vector<std::string>{}); break;
            case 9: t.pane.car(car = Car(random() % 4)); break;
            case 10: t.pane.call(call = random() % 2); break;
            case 13: t.pane.opened("weather"); break;
            case 11: person = random() % 4 == 0 && t.pane.claim(t.apps[random() % 3].id) == Pane::Where::Pane; break;
            default: t.pass(1 + random() % (what == 12 ? 2 : 12)); break;
            }
            if (person) stepped = t.time;
            const auto& now = t.pane.answer();
            CHECK(now.feature != "videos" || car == Car::Parked || now.size == 0);  // no moving picture, never late
            CHECK(!call || now.size < 2);
            if (t.said.size() > count && !person && !gone && now.why == "wanted" && before.feature == now.feature && now.size > before.size) CHECK(t.time >= stepped + 10);
            // Left alone, it is as the person wants it: nothing more moves.
            if (i % 97 == 0) {
                t.pane.middle("", {});  // a radio is folded away as long as a view that they opened is up
                t.pass(11);
                const size_t rest = t.said.size();
                t.pass(5);
                CHECK(t.said.size() == rest && now.why != "attention");
            }
        }
        CHECK(t.said.size() > 2000);
        std::printf("PASS PH-08 %zu answers in 20000 steps of chance\n", t.said.size());
    }
    return bad != 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "FAIL %s\n", e.what());
    return 1;
}
