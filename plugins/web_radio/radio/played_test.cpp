// What a crash leaves for the next process, and what it must not leave.
#include "Played.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <new>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::radio;

static State at(Phase phase, const char* station, bool wanted = true) {
    State s;
    s.phase = phase;
    s.station = station;
    s.wanted = wanted;
    return s;
}

int main() {
    const std::string file = std::string(std::getenv("TEST_TMPDIR")) + "/run/played";  // its folder is not there yet
    const auto there = [&] { return ::access(file.c_str(), F_OK) == 0; };
    // A process that dies: nothing of the object is cleaned up.
    const auto crash = [&](auto life) { life(*new Played(file)); };
    const auto before = [&] { std::string s; crash([&](Played& p) { s = p.before(); }); return s; };

    CHECK(before().empty());  // the car's start
    crash([&](Played& p) { p.changed(at(Phase::Waiting, "one")); });
    CHECK(before() == "one" && !there() && before().empty());  // once
    crash([&](Played& p) {
        p.changed(at(Phase::Playing, "one"));
        p.changed(at(Phase::Starting, "two"));  // next
        p.changed(at(Phase::Paused, "two"));    // the car took the sound: the wish stands
    });
    CHECK(before() == "two");
    crash([&](Played& p) {
        p.changed(at(Phase::Playing, "one"));
        p.changed(at(Phase::Stopped, "", false));
    });
    CHECK(!there() && before().empty());
    std::puts("PASS a crash leaves the station that was wanted last; a stop leaves nothing");

    {
        Played p(file);
        p.changed(at(Phase::Playing, "one"));
        CHECK(there());
    }
    CHECK(!there());
    std::puts("PASS an orderly end leaves nothing");

    crash([&](Played& p) { p.changed(at(Phase::Playing, "one")); });
    crash([&](Played& p) {
        CHECK(p.before() == "one");
        p.changed(at(Phase::Waiting, "one"));
        p.changed(at(Phase::Starting, "one"));
        CHECK(!there());
    });
    CHECK(before().empty());
    crash([&](Played& p) { p.changed(at(Phase::Playing, "one")); });
    crash([&](Played& p) {
        p.changed(at(Phase::Starting, "one"));
        p.changed(at(Phase::Playing, "one"));
    });
    CHECK(before() == "one");
    crash([&](Played& p) { p.changed(at(Phase::Playing, "one")); });
    crash([&](Played& p) {
        p.changed(at(Phase::Stopped, "", false));  // it did not come back, and then the person chose
        p.changed(at(Phase::Waiting, "two"));
    });
    CHECK(before() == "two");
    std::puts("PASS a station that kills the process as it comes back is not tried for ever");

    Played nowhere("/proc/no/such/played");
    CHECK(!nowhere.changed(at(Phase::Playing, "one")));
    CHECK(Played(file).changed(at(Phase::Playing, "one")));
    std::puts("PASS a place that cannot be written is said");
    return 0;
}
