// INF-T14 (IVX-INF, its table): "Fail a settings save, switch profiles and inject an old completion | Prior committed
// value survives. Zero cross-profile changes or disclosures." Of ProfileSettings.h. A save here is made while it is asked
// for, so the old completion is the old request: one made at a revision before the switch, arriving after it.
// VAL-IT34, "fail a settings write during profile switch": these, and the write that stops in its middle.
#include "ProfileSettings.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <fstream>
#include <iterator>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::plugin;

struct Seat { uint32_t heat; char greeting[24]; };
template <> struct ivx::plugin::SettingsOf<Seat> {
    template <class M, class F> static void each(M& m, F&& f) {
        f("heat", m.heat, Number{1, 0, 3, 0});
        f("greeting", m.greeting, Text{"Hello", false});
    }
};

int main() {
    const std::string state = std::string(std::getenv("TEST_TMPDIR")) + "/state";
    ::setenv("IVX_PLUGIN_STATE", state.c_str(), 1);
    ::mkdir(state.c_str(), 0700);
    using P = ProfileSettings<Seat>;
    const auto text = [](const std::string& f) { std::ifstream in(f); return std::string(std::istreambuf_iterator<char>(in), {}); };
    const std::string anna = state + "/seat/profiles/anna/settings", ben = state + "/seat/profiles/ben/settings";
    const auto with = [](uint32_t heat, const char* greeting) { Seat s{}; s.heat = heat; std::strcpy(s.greeting, greeting); return s; };

    P s("seat", "anna");
    CHECK(s.profile() == "anna" && s.now().heat == 1 && !std::strcmp(s.now().greeting, "Hello"));
    CHECK(s.set(with(3, "Hi Anna"), s.revision()) == P::Set::Done);
    const auto committed = text(anna);
    CHECK(committed == "heat=3\ngreeting=Hi Anna\n");

    // A save that fails: the value committed before stays, in the process and in its file.
    CHECK(::mkdir((anna + ".new").c_str(), 0700) == 0);
    const auto at = s.revision();
    CHECK(s.set(with(0, "Hey"), at) == P::Set::NotKept && s.now().heat == 3 && text(anna) == committed && s.revision() == at);
    CHECK(::rmdir((anna + ".new").c_str()) == 0);
    std::puts("PASS INF-T14 a failed save: the prior committed value survives, in the process and on its storage");

    // A write that stops in its middle, as on a full storage: this process may make no file longer than a few bytes.
    rlimit whole{};
    CHECK(::getrlimit(RLIMIT_FSIZE, &whole) == 0 && std::signal(SIGXFSZ, SIG_IGN) != SIG_ERR);
    const rlimit cut{committed.size() - 4, whole.rlim_max};
    std::fflush(stdout);
    CHECK(::setrlimit(RLIMIT_FSIZE, &cut) == 0);
    const auto done = s.set(with(0, "Goodbye, Anna"), at);
    CHECK(::setrlimit(RLIMIT_FSIZE, &whole) == 0);
    CHECK(done == P::Set::NotKept && s.now().heat == 3 && !std::strcmp(s.now().greeting, "Hi Anna") && s.revision() == at);
    CHECK(text(anna) == committed && ::access((anna + ".new").c_str(), F_OK) != 0);
    CHECK(P("seat", "anna").now().heat == 3 && !std::strcmp(P("seat", "anna").now().greeting, "Hi Anna"));
    std::puts("PASS VAL-IT34 a write cut in its middle: the profile stays whole, no half of the new values on storage or in the process");

    // A request made for Anna, and then Ben's profile chosen before it arrives.
    const auto annas = s.revision();
    CHECK(s.choose("ben") && s.profile() == "ben");
    CHECK(s.now().heat == 1 && !std::strcmp(s.now().greeting, "Hello"));  // Ben's, none of Anna's
    CHECK(s.set(with(2, "Hi Anna"), annas) == P::Set::Stale);              // the old one arrives
    CHECK(s.now().heat == 1 && ::access(ben.c_str(), F_OK) != 0 && text(anna) == committed);
    CHECK(s.set(with(2, "Hi Ben"), s.revision()) == P::Set::Done && text(ben) == "heat=2\ngreeting=Hi Ben\n" && text(anna) == committed);
    CHECK(s.set(with(0, "late"), s.revision() - 1) == P::Set::Stale && s.now().heat == 2);  // overtaken: also stale
    std::puts("PASS INF-T14 profiles switched and an old request injected: stale, zero cross-profile changes or disclosures");

    CHECK(s.choose("anna") && s.now().heat == 3 && !std::strcmp(s.now().greeting, "Hi Anna"));
    CHECK(P("seat", "ben").now().heat == 2);  // after a restart as before
    for (const char* bad : {"", "../ben", "Anna", "a/b", "a b", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}) CHECK(!s.choose(bad) && s.profile() == "anna");
    CHECK(s.set(with(9, "x"), s.revision()) == P::Set::Wrong && s.wrong() == "heat" && s.now().heat == 3);
    std::puts("PASS INF-T14 each profile has its own, back again and after a restart; a name that is no folder's is refused");
    return 0;
}
