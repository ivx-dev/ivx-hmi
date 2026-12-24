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
    std::vector<PaneApp> apps{{"videos", false, true, true}, {"web-radio", false, false, true}, {"navigation", true, false, true}};
    explicit Table(const char* rules) : pane(rules, [this](const PaneAnswer& a) { said.push_back(a); }, [this] { return time; }) {
        pane.apps(apps);
        pane.car(Car::Parked);
    }
    void pass(int seconds) { while (seconds--) ++time, pane.tick(); }
    bool shows(const std::string& feature, int size) const { return pane.answer().feature == feature && pane.answer().size == size; }
};

int main(int argc, char** argv) try {
    if (argc < 2) return 2;
    {   // Opened, larger, smaller, folded, its tab, the cross; every one at once.
        Table t(argv[1]);
        CHECK(t.said.empty() && t.shows("", 0));
        CHECK(t.pane.ask("web-radio") && t.shows("web-radio", 1));
        CHECK(!t.pane.ask("nobody") && t.pane.step(1) && t.shows("web-radio", 2) && !t.pane.step(1));
        CHECK(t.pane.step(-1) && t.pane.step(-1) && t.shows("web-radio", 0) && !t.pane.step(-1));
        t.pass(60);
        CHECK(t.shows("web-radio", 0));  // it stays folded
        CHECK(t.pane.ask("web-radio") && t.shows("web-radio", 1) && t.pane.hide() && t.shows("web-radio", 0));
        CHECK(t.pane.close() && t.shows("", 0) && !t.pane.close() && !t.pane.step(1));
        for (const auto& a : t.said) CHECK(!a.now);
        std::puts("PASS PH-01 opened, a step at a time, folded, its tab, closed");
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
    {   // Navigation's step smaller is "not now".
        Table t(argv[1]);
        t.pane.ask("navigation"), t.pane.step(1);
        CHECK(t.pane.step(-1) && t.shows("navigation", 1) && !t.pane.step(-1));
        t.pass(9);
        CHECK(t.shows("navigation", 1));
        t.pass(1);
        CHECK(t.shows("navigation", 2));
        CHECK(t.pane.step(-1) && t.pane.step(1) && t.shows("navigation", 2));
        std::puts("PASS PH-04 navigation made smaller comes back, and no swipe takes it off the screen");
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
        CHECK(t.pane.claim("web-radio") == Pane::Claimed::Pane && t.shows("web-radio", 1));
        CHECK(t.pane.claim("videos") == Pane::Claimed::Middle && t.shows("web-radio", 1));
        CHECK(t.pane.claim("web-radio") == Pane::Claimed::Pane && t.pane.claim("nobody") == Pane::Claimed::Denied);
        CHECK(t.pane.ask("videos") && t.shows("videos", 1));  // the person's does take it, after her claim too
        t.apps[0].able = false;
        t.pane.apps(t.apps);
        CHECK(t.shows("", 0) && !t.pane.ask("videos") && t.pane.claim("videos") == Pane::Claimed::Denied);
        t.apps[0].able = true;
        t.pane.apps(t.apps);
        CHECK(t.pane.ask("videos") && t.shows("videos", 1));
        t.apps.erase(t.apps.begin());
        t.pane.apps(t.apps);
        CHECK(t.shows("", 0) && !t.pane.ask("videos") && t.pane.ask("web-radio"));
        // Nina's card in the middle is no matter of the pane's: its application goes, and nothing here is left open.
        t.apps = {{"web-radio", false, false, true}, {"weather-pane", false, false, true}};
        t.pane.apps(t.apps);
        CHECK(t.pane.claim("weather-pane") == Pane::Claimed::Middle);
        t.apps.pop_back();
        t.pane.apps(t.apps);
        CHECK(t.shows("web-radio", 1));
        std::puts("PASS PH-07 the person's application takes the pane, Nina's does not; one that is gone leaves it");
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
            switch (const auto what = random() % 14) {
            case 0: person = t.pane.ask(t.apps[random() % 3].id); break;
            case 1: case 2: person = t.pane.step(1); break;
            case 3: person = t.pane.step(-1); break;
            case 4: person = random() % 4 == 0 && t.pane.hide(); break;
            case 5: gone = random() % 6 == 0 && t.pane.close(); break;
            case 6: t.pane.turned(); break;
            case 7: t.pane.middle("weather", {"weather"}); break;
            case 8: t.pane.middle("", random() % 2 ? std::vector<std::string>{"weather"} : std::vector<std::string>{}); break;
            case 9: t.pane.car(car = Car(random() % 4)); break;
            case 10: t.pane.call(call = random() % 2); break;
            case 11: if (random() % 4 == 0) t.pane.claim(t.apps[random() % 3].id); break;
            default: t.pass(1 + random() % (what == 12 ? 2 : 12)); break;
            }
            if (person) stepped = t.time;
            const auto& now = t.pane.answer();
            CHECK(now.feature != "videos" || car == Car::Parked || now.size == 0);  // no moving picture, never late
            CHECK(!call || now.size < 2);
            if (t.said.size() > count && !person && !gone && now.why == "wanted" && before.feature == now.feature) CHECK(t.time >= stepped + 10);
            // Left alone, it is as the person wants it: nothing more moves.
            if (i % 97 == 0) {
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
