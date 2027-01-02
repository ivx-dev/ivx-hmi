// The FM radio's process (plugins/fm_radio) with the audio service's fixture at its node address, and nothing of Nina:
//   fm_radio_test PROCESS CONFIG FIXTURE PLUGIN_YAML PROFILE PROFILE_CONFIG
//
// HMI-T02 (IVX-HMI, its table), the service's half: "Native radio with Nina stopped | Native operation continues".
// AUD-T27 (IVX-AUD), the radio's half: "Nina offline | Native audio remains usable". IVX-IMP M2: "Native FM/volume
// independent of Nina" (the volume is the audio service's, not this). Of IVX-INF 4.2: "Reuse an existing valid playback
// lease or acquire a new one before unmuting ... Never report audible playback from a tune result alone." Its tuner is the
// stand-in: there is no receiver, so INF-T01 ("Zero remote requests or substituted demo data") is not claimed here.
//
// INF-T14 (IVX-INF 4.6, its table), at a plugin: "Fail a settings save, switch profiles and inject an old completion |
// The earlier value survives; nothing changes or shows across profiles." The profile is the active profile's node's
// (plugins/profile). SEC-T02's half (IVX-SEC): a request that names a profile in its payload is refused.
#include "NodeRef.hh"
#include "TipcMux.hh"
#include "lib/FmRadioPlugin.hh"

#include <dirent.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <thread>

namespace rt = ::theia::runtime;
using namespace system_fm_radio;

static int process = 0, fixture = 0, profiles = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); \
    if (process > 0) kill(process, SIGKILL); if (fixture > 0) kill(fixture, SIGKILL); if (profiles > 0) kill(profiles, SIGKILL); \
    std::_Exit(1); } } while (false)

struct Fm { static constexpr const char* kNodeName = "fm_radio_plugin"; };
template <class Answer, class Request> static Answer ask(const Request& m) {
    rt::RemoteRef<Fm, 0xD0495301u, 21u> fm;
    for (int i = 0; i < 50 && !fm.connect(100); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto r = rt::call<Answer>(fm, m, 0, 3000);
    CHECK(r.tag == rt::CallTag::Reply);
    return r.reply;
}
template <size_t N> static void put(char (&to)[N], const std::string& from) { to[from.copy(to, N - 1)] = '\0'; }

static FmState now() { return ask<FmState>(FmNow{}); }
static bool until(const std::function<bool(const FmState&)>& is, int ms = 5000) {
    for (int waited = 0; waited < ms; waited += 50) {
        if (is(now())) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
}
static FmReason tune(uint32_t hz) { FmTune m{}; m.frequency_hz = hz; return ask<FmAnswer>(m).reason; }
static FmReason play() { return ask<FmAnswer>(FmPlay{}).reason; }
static FmReason profile(const char* name) { FmProfile m{}; put(m.name, name); return ask<FmAnswer>(m).reason; }
static FmReason save(uint32_t slot, uint64_t expected = 0) { FmSave m{}; m.slot = slot; m.expected = expected; return ask<FmAnswer>(m).reason; }

// The active profile's node, as a later login would switch it (plugins/profile). The radio reads it only: its switch's
// messages are declared here, as the radio's own header does for what it uses (guarded, each once).
#ifndef THEIA_CODEC_system_profile_ProfileSwitch
#define THEIA_CODEC_system_profile_ProfileSwitch
THEIA_DECLARE_REMOTE_CODEC(system_profile_ProfileSwitch)
#endif
#ifndef THEIA_CODEC_system_profile_ProfileAnswer
#define THEIA_CODEC_system_profile_ProfileAnswer
THEIA_DECLARE_REMOTE_CODEC(system_profile_ProfileAnswer)
#endif
struct Profiles { static constexpr const char* kNodeName = "profile_plugin"; };
template <class Answer, class Request> static Answer askProfiles(const Request& m) {
    rt::RemoteRef<Profiles, 0xD0495301u, 22u> node;
    for (int i = 0; i < 50 && !node.connect(100); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto r = rt::call<Answer>(node, m, 0, 3000);
    CHECK(r.tag == rt::CallTag::Reply);
    return r.reply;
}
static void switchTo(const char* name) {
    system_profile_ProfileSwitch m{};
    put(m.profile, name);
    m.expected_epoch = askProfiles<system_profile_ActiveProfile>(system_profile_ProfileNow{}).epoch;
    CHECK(askProfiles<system_profile_ProfileAnswer>(m).reason == system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK);
}

// The audio service's fixture: its commands on stdin, "done" on stdout (audiod/fixture.cpp).
static int toFixture = -1, fromFixture = -1;
static std::string seen;
static bool saw(const std::string& word, int ms = 10000) {
    for (int waited = 0; seen.find(word) == std::string::npos && waited < ms; waited += 50) {
        pollfd p{fromFixture, POLLIN, 0};
        if (poll(&p, 1, 50) == 1) {
            char buffer[512];
            const auto n = read(fromFixture, buffer, sizeof buffer);
            if (n <= 0) return false;
            seen.append(buffer, size_t(n));
        }
    }
    return seen.find(word) != std::string::npos;
}
static void tell(const std::string& command) {
    seen.clear();
    const std::string line = command + "\n";
    CHECK(write(toFixture, line.data(), line.size()) == ssize_t(line.size()) && saw("done\n"));
}

// Its sockets of the internet's families, bound or not, used or not.
static int networked(int pid) {
    const int self = int(syscall(SYS_pidfd_open, pid, 0));
    CHECK(self >= 0);
    int n = 0, asked = 0;
    const std::string fds = "/proc/" + std::to_string(pid) + "/fd";
    DIR* d = opendir(fds.c_str());
    CHECK(d);
    while (const dirent* e = readdir(d)) {
        char to[64] = {};
        if (readlink((fds + "/" + e->d_name).c_str(), to, sizeof to - 1) <= 0 || std::strncmp(to, "socket:[", 8)) continue;
        const int fd = int(syscall(SYS_pidfd_getfd, self, std::atoi(e->d_name), 0));
        CHECK(fd >= 0);
        int family = 0;
        socklen_t size = sizeof family;
        CHECK(getsockopt(fd, SOL_SOCKET, SO_DOMAIN, &family, &size) == 0);
        n += family == AF_INET || family == AF_INET6 || family == AF_PACKET;
        ++asked;
        close(fd);
    }
    closedir(d);
    close(self);
    CHECK(asked > 0);
    return n;
}

static bool write(const std::string& file, const std::string& text) {
    std::ofstream out(file);
    out << text;
    return bool(out);
}
static std::string read(const std::string& file) {
    std::ifstream in(file);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

int main(int, char** argv) {
    const std::string tmp = std::getenv("TEST_TMPDIR"), root = tmp + "/audio", state = tmp + "/state";
    for (const auto& d : {root, root + "/plugins", root + "/plugins/fm-radio", root + "/services", state}) ::mkdir(d.c_str(), 0700);
    CHECK(write(root + "/plugins/fm-radio/plugin.yaml", read(argv[4])) &&
          write(root + "/services/fm-tuner.yaml", "name: fm-tuner\nunit: fm-tuner.service\nsocket: unix:///run/fm-tuner/socket\naudio: {role: Music}\n"));
    char shortly[] = "/tmp/fm.XXXXXX";  // a socket's path is short
    CHECK(mkdtemp(shortly));
    const std::string socket = std::string(shortly) + "/audio.sock";

    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    mux.start();
    int in[2], out[2];
    CHECK(pipe(in) == 0 && pipe(out) == 0);
    fixture = fork();
    if (!fixture) {
        dup2(in[0], 0);
        dup2(out[1], 1);
        execl(argv[3], argv[3], "--socket", socket.c_str(), "--plugins", (root + "/plugins").c_str(), "--services",
              (root + "/services").c_str(), "--node", nullptr);
        std::_Exit(127);
    }
    close(in[0]);
    close(out[1]);
    toFixture = in[1];
    fromFixture = out[0];
    CHECK(saw("listening"));
    tell("play fm-tuner.service");

    setenv("IVX_PLUGIN_STATE", state.c_str(), 1);
    profiles = fork();
    if (!profiles) {
        setenv("THEIA_CONFIG", argv[6], 1);
        execl(argv[5], argv[5], nullptr);
        std::_Exit(127);
    }
    askProfiles<system_profile_ActiveProfile>(system_profile_ProfileNow{});  // there before the radio starts
    setenv("THEIA_CONFIG", argv[2], 1);
    process = fork();
    if (!process) {
        execl(argv[1], argv[1], nullptr);
        std::_Exit(127);
    }

    // ---- HMI-T02, AUD-T27: nothing of Nina is started here; the radio tunes, takes its turn and is heard.
    CHECK(until([](const FmState& s) { return s.phase == FM_PHASE_NO_STATION; }));  // where the tuner is: no station at 87.5
    auto s = now();
    CHECK(std::string(s.tuner) == "stand-in" && std::string(s.profile) == "default" && !s.audible);
    const auto band = ask<FmBand>(FmBandGet{});
    CHECK(std::string(band.plan) == "eu-fm" && band.least_hz == 87500000 && band.most_hz == 108000000 && band.step_hz == 100000);
    CHECK(tune(88600000) == FM_REASON_PENDING && now().phase == FM_PHASE_TUNING && now().confirmed_hz == 0);
    CHECK(until([](const FmState& s) { return s.phase == FM_PHASE_TUNED; }));
    s = now();
    CHECK(s.confirmed_hz == 88600000 && s.name_known && std::string(s.name) == "FJORD FM" && s.stereo_known && s.stereo && !s.audible);
    const auto asked = play();
    CHECK(asked == FM_REASON_PENDING || asked == FM_REASON_DONE);
    CHECK(until([](const FmState& s) { return s.audible; }));
    tell("volume");
    CHECK(seen.find("volume fm-tuner.service 1") != std::string::npos);
    CHECK(networked(process) == 0);
    std::puts("PASS HMI-T02 AUD-T27 (service) with Nina's core not running and no network: tuned, its turn asked of the audio service, heard");

    // ---- Its turn, as the audio service decides it.
    tell("call");
    CHECK(until([](const FmState& s) { return !s.audible && s.wanted; }));
    tell("end");
    CHECK(until([](const FmState& s) { return s.audible; }));
    CHECK(tune(91300000) == FM_REASON_PENDING && !now().audible);  // gated while it retunes, the lease kept
    CHECK(until([](const FmState& s) { return s.phase == FM_PHASE_TUNED && s.audible; }));
    tell("take");
    CHECK(until([](const FmState& s) { return !s.audible && !s.wanted && s.problem == FM_PROBLEM_OTHER_SOURCE; }));
    play();
    CHECK(until([](const FmState& s) { return s.audible; }));
    tell("endmedia");  // "Stop.", said to Nina: no other source has the sound
    CHECK(until([](const FmState& s) { return !s.audible && !s.wanted; }) && now().problem == FM_PROBLEM_NONE);
    std::puts("PASS FM-03 paused by a call and back after it, gated while it retunes, given up to another source: as the audio service says");

    // ---- A profile's presets, kept where its settings are: the profile is the active profile's node's.
    switchTo("anna");
    CHECK(std::string(now().profile) == "anna" && save(0) == FM_REASON_DONE && now().presets_hz[0] == 91300000);
    CHECK(read(state + "/fm-radio/profiles/anna/settings").find("slot1=91300") != std::string::npos);
    switchTo("ben");
    CHECK(std::string(now().profile) == "ben" && now().presets_hz[0] == 0);
    switchTo("anna");
    CHECK(std::string(now().profile) == "anna" && now().presets_hz[0] == 91300000);
    std::puts("PASS FM-04 each profile its own presets, in its own file, of the profile the active profile's node says");

    // ---- SEC-T02's half: a request that names a profile is no credential.
    CHECK(profile("ben") == FM_REASON_REFUSED && std::string(now().profile) == "anna" && now().presets_hz[0] == 91300000);
    CHECK(profile("anna") == FM_REASON_REFUSED);
    std::puts("PASS SEC-T02 (half) a request that names a profile in its payload is refused, and whose presets stays");

    // ---- VAL-IT34 and INF-T14: an old completion after a switch, and a save that fails.
    const uint64_t seen = now().tuning;  // a save asked while anna's were in use ...
    const std::string annas = read(state + "/fm-radio/profiles/anna/settings");
    switchTo("ben");
    CHECK(save(1, seen) == FM_REASON_STALE);  // ... comes after the switch to ben: it changes nothing
    auto b = now();
    CHECK(std::string(b.profile) == "ben" && b.presets_hz[0] == 0 && b.presets_hz[1] == 0);
    CHECK(read(state + "/fm-radio/profiles/ben/settings").find("91300") == std::string::npos);
    CHECK(read(state + "/fm-radio/profiles/anna/settings") == annas);
    if (geteuid() != 0) {  // as root a folder cannot be made unwritable
        const std::string bens = state + "/fm-radio/profiles/ben";
        CHECK(::chmod(bens.c_str(), 0500) == 0);
        CHECK(save(1) == FM_REASON_NOT_KEPT && now().presets_hz[1] == 0);  // not stored: as before
        CHECK(::chmod(bens.c_str(), 0700) == 0);
        CHECK(now().presets_hz[1] == 0 && read(bens + "/settings").find("91300") == std::string::npos);
        std::puts("PASS INF-T14 an old completion after a switch changes nothing and shows nothing across profiles; a save that fails keeps the earlier value");
    } else {
        std::puts("PASS INF-T14 (its switch half) an old completion after a switch changes nothing and shows nothing across profiles");
        std::puts("NOT_RUN INF-T14 (its failed save) as root a folder cannot be made unwritable");
    }

    // ---- The audio service goes: it says so, and is not heard.
    CHECK(play() == FM_REASON_PENDING || now().wanted);
    CHECK(until([](const FmState& s) { return s.audible; }));
    kill(fixture, SIGKILL);
    waitpid(fixture, nullptr, 0);
    fixture = 0;
    CHECK(until([](const FmState& s) { return !s.audible && s.problem == FM_PROBLEM_AUDIO_GONE; }));
    CHECK(play() == FM_REASON_REFUSED && now().problem == FM_PROBLEM_AUDIO_NO_ANSWER && !now().audible);
    CHECK(networked(process) == 0);
    std::puts("PASS FM-05 without the audio service it is not heard, and says why");

    kill(process, SIGTERM);
    waitpid(process, nullptr, 0);
    kill(profiles, SIGKILL);
    waitpid(profiles, nullptr, 0);
    ::unlink(socket.c_str());
    ::rmdir(shortly);
    return 0;
}
