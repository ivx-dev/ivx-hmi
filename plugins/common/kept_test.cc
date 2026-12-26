// What a crash leaves for the next process, and what it must not leave.
#include "Kept.h"

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::plugin;

int main() {
    ::unsetenv("IVX_PLUGIN_RUN");
    CHECK(folder(Folder::Run, "x") == "/run/ivx-plugins/x" && folder(Folder::State, "x") == "/var/lib/ivx-plugin-state/x");
    const std::string run = std::string(std::getenv("TEST_TMPDIR")) + "/run", file = run + "/x/goes-on";
    ::setenv("IVX_PLUGIN_RUN", run.c_str(), 1);
    CHECK(folder(Folder::Run, "x") == run + "/x");
    CHECK(!Kept("x").keep("one"));  // no such folder: it is not made here, and it is said
    CHECK(::mkdir(run.c_str(), 0700) == 0 && ::mkdir((run + "/x").c_str(), 0700) == 0);
    std::puts("PASS the folders of a plugin; one that is missing is said");

    const auto there = [&] { return ::access(file.c_str(), F_OK) == 0; };
    // A process that dies: nothing of the object is cleaned up.
    const auto crash = [&](auto life) { life(*new Kept("x")); };
    const auto before = [&] { std::string s; crash([&](Kept& k) { s = k.before(); }); return s; };

    CHECK(before().empty());  // the car's start
    crash([](Kept& k) { CHECK(k.keep("one\ntwo ")); });
    CHECK(before() == "one\ntwo " && !there() && before().empty());  // whole, and once
    crash([](Kept& k) { CHECK(k.keep("one") && k.keep("two")); });
    CHECK(before() == "two");
    crash([](Kept& k) { CHECK(k.keep("one") && k.keep("")); });
    CHECK(!there() && before().empty());
    std::puts("PASS a crash leaves the last word; an empty one leaves nothing");

    {
        Kept k("x");
        CHECK(k.keep("one") && there());
    }
    CHECK(!there());
    std::puts("PASS an orderly end leaves nothing");

    crash([](Kept& k) { k.keep("one"); });
    crash([&](Kept& k) { CHECK(k.before() == "one" && k.keep("one") && !there()); });
    CHECK(before().empty());
    crash([](Kept& k) { k.keep("one"); });
    crash([](Kept& k) { CHECK(k.keep("one") && k.held()); });
    CHECK(before() == "one");
    crash([](Kept& k) { k.keep("one"); });
    crash([](Kept& k) { CHECK(k.keep("") && k.keep("two")); });  // it did not come back, and then the person chose
    CHECK(before() == "two");
    std::puts("PASS what kills the process as it is taken up again is not tried for ever");

    crash([&](Kept& k) {
        CHECK(k.keep("one") && ::mkdir((file + ".new").c_str(), 0700) == 0);
        CHECK(!k.keep("two") && !there() && !k.keep("two"));
        CHECK(::rmdir((file + ".new").c_str()) == 0 && k.keep("two"));
    });
    CHECK(before() == "two");
    std::puts("PASS what cannot be written leaves no old word behind");

    // With a time: an orderly end keeps it too, for the process that comes soon.
    const auto ended = file + ".ended";
    const auto life = [&](auto what) { Kept k("x", 60); what(k); };
    const auto left = [&] { std::string got; crash([&](Kept&) {}); life([&](Kept& k) { got = k.before(); k.keep(""); }); return got; };
    life([](Kept& k) { CHECK(k.before().empty() && k.keep("one")); });
    CHECK(!there() && ::access(ended.c_str(), F_OK) == 0);
    life([](Kept& k) { CHECK(k.before() == "one"); });        // ended again before it was taken up
    life([](Kept& k) { CHECK(k.before() == "one" && k.keep("one") && k.held() && k.keep("")); });       // and given up
    life([](Kept& k) { CHECK(k.before().empty() && k.keep("two")); });
    const timespec long_ago[2] = {{::time(nullptr) - 61, 0}, {::time(nullptr) - 61, 0}};
    CHECK(::utimensat(AT_FDCWD, ended.c_str(), long_ago, 0) == 0);
    life([](Kept& k) { CHECK(k.before().empty()); });         // turned on again later
    CHECK(::access(ended.c_str(), F_OK) != 0);
    life([](Kept& k) { k.keep("three"); });
    CHECK(left().empty());                                    // one without a time takes nothing of it, and leaves nothing
    std::puts("PASS an orderly end with a time: what went on goes on in a process that begins soon, and not later");
    return 0;
}
