// The active profile's process (plugins/profile), asked as plugins and a later login would: profile_test PROCESS CONFIG
//
// IVX-INF 4.6: "For a profile preference, set(key, value, expectedRevision) confirms only after validated, atomic
// persistence. On storage failure retain the previous value. On profile switch invalidate old requests and rebuild the
// permitted catalogue." IVX-SEC 4.1: a switch "first closes admission atomically and invalidates the profile
// generation". The ruling (ivx s-fd30baf8): one profile, the account's; every start takes it; a switch is an
// operation only. Here: PR-01 a switch from the epoch seen, kept before it is told; PR-02 another epoch or a name that
// is no folder's changes nothing; PR-03 every start takes the account's, at an epoch never given before; PR-04 an
// epoch that cannot be kept is no switch. VAL-IT34: PR-04, the switch whose own write fails.
#include "NodeRef.hh"
#include "TipcMux.hh"
#include "lib/ProfilePlugin.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

namespace rt = ::theia::runtime;
using namespace system_profile;
using namespace system_ivx_plugin;

static int process = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); if (process > 0) kill(process, SIGKILL); std::_Exit(1); } } while (false)

struct Profile { static constexpr const char* kNodeName = "profile_plugin"; };
template <class Answer, class Request> static Answer ask(const Request& m) {
    rt::RemoteRef<Profile, 0xD0495301u, 22u> profile;
    for (int i = 0; i < 50 && !profile.connect(100); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto r = rt::call<Answer>(profile, m, 0, 1000);
    CHECK(r.tag == rt::CallTag::Reply);
    return r.reply;
}
template <size_t N> static void put(char (&to)[N], const std::string& from) { to[from.copy(to, N - 1)] = '\0'; }

static ActiveProfile now() { return ask<ActiveProfile>(ProfileNow{}); }
static ProfileAnswer change(const std::string& name, uint64_t expected) {
    ProfileSwitch m{};
    put(m.profile, name);
    m.expected_epoch = expected;
    return ask<ProfileAnswer>(m);
}
static bool is(const ActiveProfile& a, const char* name, uint64_t epoch) { return std::string(a.profile) == name && a.epoch == epoch; }
static std::string read(const std::string& f) { std::ifstream in(f); return std::string(std::istreambuf_iterator<char>(in), {}); }

static void start(const char* program) {
    process = fork();
    if (!process) {
        execl(program, program, nullptr);
        std::_Exit(127);
    }
}
static void stop() {
    kill(process, SIGKILL);
    waitpid(process, nullptr, 0);
    // its name gone from TIPC before the next is asked
    rt::RemoteRef<Profile, 0xD0495301u, 22u> profile;
    for (int i = 0; i < 50 && profile.connect(20); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

int main(int, char** argv) {
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    mux.start();
    const std::string state = std::string(std::getenv("TEST_TMPDIR")) + "/state", own = state + "/profile";
    setenv("IVX_PLUGIN_STATE", state.c_str(), 1);
    ::mkdir(state.c_str(), 0700);
    setenv("THEIA_CONFIG", argv[2], 1);
    start(argv[1]);
    const auto ok = PLUGIN_OK, refused = PLUGIN_REFUSED, invalid = PLUGIN_INVALID;

    CHECK(is(now(), "default", 1) && read(own + "/settings") == "epoch=1\n");
    std::puts("PASS PR-00 the account's profile at the first start, epoch 1, kept");

    auto a = change("anna", 1);
    CHECK(a.reason == ok && a.has_active && is(a.active, "anna", 2) && is(now(), "anna", 2) && read(own + "/settings") == "epoch=2\n");
    std::puts("PASS PR-01 a switch from the epoch seen: the next epoch, kept before it is answered");

    a = change("ben", 1);  // an answer to what was asked before the switch
    CHECK(a.reason == refused && is(a.active, "anna", 2));
    for (const char* bad : {"", "../anna", "Anna", "an na", "a/b", ".", "-x\n"}) {  // (32 cannot be sent: the field ends at 31)
        a = change(bad, 2);
        CHECK(a.reason == invalid && is(a.active, "anna", 2));
    }
    a = change("abcdefghijklmnopqrstuvwxyz-_123", 2);  // 31, - and _
    CHECK(a.reason == ok && is(a.active, "abcdefghijklmnopqrstuvwxyz-_123", 3));
    a = change("abcdefghijklmnopqrstuvwxyz-_123", 3);  // the same: nothing changes
    CHECK(a.reason == ok && is(a.active, "abcdefghijklmnopqrstuvwxyz-_123", 3) && read(own + "/settings") == "epoch=3\n");
    std::puts("PASS PR-02 another epoch is refused, a name that is no folder's is invalid, the same profile changes nothing; the answer says what stands");

    stop();
    start(argv[1]);
    CHECK(is(now(), "default", 4) && read(own + "/settings") == "epoch=4\n");
    std::puts("PASS PR-03 every start takes the account's, at an epoch never given before");

    if (geteuid() != 0) {  // a folder that cannot be written: root writes anyway
        CHECK(::chmod(own.c_str(), 0500) == 0);
        a = change("ben", 4);
        CHECK(a.reason == refused && is(a.active, "default", 4) && is(now(), "default", 4));
        CHECK(::chmod(own.c_str(), 0700) == 0);
        a = change("ben", 4);
        CHECK(a.reason == ok && is(a.active, "ben", 5) && read(own + "/settings") == "epoch=5\n");
        std::puts("PASS PR-04 an epoch that cannot be kept is no switch: the profile and the epoch stay");
    } else {
        std::puts("NOT_RUN PR-04 as root a folder cannot be made unwritable");
    }

    stop();
    std::fflush(stdout);
    return 0;
}
