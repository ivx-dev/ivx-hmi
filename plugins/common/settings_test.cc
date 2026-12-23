// What a person set stays, and what an update or a broken file makes of it.
#include "Settings.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::plugin;

enum Unit { Unknown, Celsius, Fahrenheit };
struct Old { uint32_t step; float gain; bool on; Unit unit; char place[12]; char feed[32]; };
struct New { uint32_t step; Unit unit; char place[12]; int32_t added; };

constexpr Option Units[] = {{1, "CELSIUS"}, {2, "FAHRENHEIT"}}, Less[] = {{2, "FAHRENHEIT"}, {3, "KELVIN"}};
template <> struct ivx::plugin::SettingsOf<Old> {
    template <class M, class F> static void each(M& m, F&& f) {
        f("step", m.step, Number{5, 1, 100, 0});
        f("gain", m.gain, Number{0.7, 0.7, 1.5, 0.1});
        f("on", m.on, Toggle{true});
        f("unit", m.unit, Choice{1, Units, 2});
        f("place", m.place, Text{"Bern", false});
        f("feed", m.feed, Text{"", true});
    }
};
template <> struct ivx::plugin::SettingsOf<New> {  // after an update: a smaller range, a choice gone, one more
    template <class M, class F> static void each(M& m, F&& f) {
        f("step", m.step, Number{5, 1, 10, 0});
        f("unit", m.unit, Choice{2, Less, 2});
        f("place", m.place, Text{"Bern", false});
        f("added", m.added, Number{-3, -10, 10, 0});
    }
};
struct Told { bool has_settings; Old settings; uint16_t set_back_count; char set_back[16][32]; };

int main() {
    const std::string state = std::string(std::getenv("TEST_TMPDIR")) + "/state", file = state + "/x/settings";
    ::setenv("IVX_PLUGIN_STATE", state.c_str(), 1);
    using S = Settings<Old>;
    const auto text = [&](const std::string& f) { std::ifstream in(f); return std::string(std::istreambuf_iterator<char>(in), {}); };
    const auto put = [&](const std::string& t) { std::ofstream(file) << t; };
    {
        S s("x");
        const auto& m = s.now();
        CHECK(m.step == 5 && m.gain == 0.7f && m.on && m.unit == Celsius && !std::strcmp(m.place, "Bern") && !*m.feed);
        CHECK(s.setBack().empty() && s.said().empty());
        CHECK(s.set(m) == S::Set::NotKept);  // no folder: it is not made here
        CHECK(::mkdir(state.c_str(), 0700) == 0 && ::mkdir((state + "/x").c_str(), 0700) == 0);
        auto next = m;
        next.step = 50, next.on = false, next.unit = Fahrenheit, next.gain = 0.1f + 0.7f;
        std::strcpy(next.place, "a=b \\ ü"), std::strcpy(next.feed, "https://a.org/x");
        CHECK(s.set(next) == S::Set::Done && s.now().step == 50);
    }
    {
        S s("x");
        const auto& m = s.now();
        CHECK(m.step == 50 && !m.on && m.unit == Fahrenheit && m.gain == 0.1f + 0.7f && !std::strcmp(m.place, "a=b \\ ü"));
        CHECK(!std::strcmp(m.feed, "https://a.org/x") && s.said().empty());
    }
    std::puts("PASS defaults first; what was set is there for the next process, every kind of it");

    {
        S s("x");
        const auto before = text(file);
        const auto refused = [&](const char* key, auto change) {
            auto next = s.now();
            change(next);
            return s.set(next) == S::Set::Wrong && s.wrong() == key && s.now().step == 50 && text(file) == before;
        };
        CHECK(refused("step", [](Old& m) { m.step = 101; }) && refused("step", [](Old& m) { m.step = 0; }));
        CHECK(refused("gain", [](Old& m) { m.gain = 0.f / 0.f; }));
        CHECK(refused("unit", [](Old& m) { m.unit = Unknown; }));
        CHECK(refused("place", [](Old& m) { std::strcpy(m.place, "a\nb=c"); }));
        for (const char* url : {"ftp://a.org", "a.org", "https://", "https:///x", "http://a b"})
            CHECK(refused("feed", [&](Old& m) { std::strcpy(m.feed, url); }));
        // A folder that takes no file: nothing changes, and it is said.
        CHECK(::mkdir((file + ".new").c_str(), 0700) == 0);
        auto next = s.now();
        next.step = 7;
        CHECK(s.set(next) == S::Set::NotKept && s.now().step == 50 && text(file) == before);
        CHECK(::rmdir((file + ".new").c_str()) == 0);
    }
    std::puts("PASS a value out of its limits, or one that cannot be kept, changes nothing; which one is said");

    {
        Settings<New> s("x");
        CHECK(s.now().step == 5 && s.now().unit == Fahrenheit && !std::strcmp(s.now().place, "a=b \\ ü") && s.now().added == -3);
        CHECK(s.setBack() == std::vector<std::string>{"step"} && s.said().size() == 1);
        CHECK(s.set(s.now()) == Settings<New>::Set::Done && s.setBack().empty());
        CHECK(Settings<New>("x").setBack().empty());
    }
    put("step=6 \nunit=CELSIUS\nplace=much too long for it\nadded=9\n");
    CHECK((Settings<New>("x").setBack() == std::vector<std::string>{"step", "unit", "place"}) && Settings<New>("x").now().added == 9);
    put("step=6x\ngain=9\non=yes\n");
    S back("x");
    CHECK((back.setBack() == std::vector<std::string>{"step", "gain", "on"}) && back.now().on);
    Told told{};
    back.tell(told);
    CHECK(told.has_settings && told.settings.step == 5 && told.set_back_count == 3 && !std::strcmp(told.set_back[2], "on"));
    std::puts("PASS after an update: what does not fit goes back to its default, alone, and is said until the next set");

    for (const char* broken : {"", "step", "=5\n", "step=50\nrubbish\n", "step=50\nga", "on=true\nstep=5"}) {
        put(broken);
        S s("x");
        CHECK(s.now().step == 5 && s.setBack().empty() && s.said().size() == 1);
        CHECK(::access(file.c_str(), F_OK) != 0 && text(file + ".unreadable") == broken);
    }
    std::puts("PASS a file that is none is set aside, never deleted, and stops nothing");
    return 0;
}
