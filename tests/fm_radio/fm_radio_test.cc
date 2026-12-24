// The FM radio's process (plugins/fm_radio) with the audio service's fixture at its node address, and nothing of Nina:
//   fm_radio_test PROCESS CONFIG FIXTURE PLUGIN_YAML
//
// HMI-T02 (IVX-HMI, its table), the service's half: "Native radio with Nina stopped | Native operation continues".
// AUD-T27 (IVX-AUD), the radio's half: "Nina offline | Native audio remains usable". IVX-IMP M2: "Native FM/volume
// independent of Nina" (the volume is the audio service's, not this). Of IVX-INF 4.2: "Reuse an existing valid playback
// lease or acquire a new one before unmuting ... Never report audible playback from a tune result alone." Its tuner is the
// stand-in: there is no receiver, so INF-T01 ("Zero remote requests or substituted demo data") is not claimed here.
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

static int process = 0, fixture = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); \
    if (process > 0) kill(process, SIGKILL); if (fixture > 0) kill(fixture, SIGKILL); std::_Exit(1); } } while (false)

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
static FmReason save(uint32_t slot) { FmSave m{}; m.slot = slot; return ask<FmAnswer>(m).reason; }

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

// Its sockets of the internet's families, bound or not, used or not (as tests/navigation asks).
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

    setenv("THEIA_CONFIG", argv[2], 1);
    setenv("IVX_PLUGIN_STATE", state.c_str(), 1);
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
    std::puts("PASS FM-03 paused by a call and back after it, gated while it retunes, given up to another source: as the audio service says");

    // ---- A profile's presets, kept where its settings are.
    CHECK(profile("anna") == FM_REASON_DONE && save(0) == FM_REASON_DONE && now().presets_hz[0] == 91300000);
    CHECK(read(state + "/fm-radio/profiles/anna/settings").find("slot1=91300") != std::string::npos);
    CHECK(profile("ben") == FM_REASON_DONE && now().presets_hz[0] == 0);
    CHECK(profile("../anna") == FM_REASON_INVALID && std::string(now().profile) == "ben");
    CHECK(profile("anna") == FM_REASON_DONE && now().presets_hz[0] == 91300000);
    std::puts("PASS FM-04 each profile its own presets, in its own file; a name that is no profile changes nothing");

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
    ::unlink(socket.c_str());
    ::rmdir(shortly);
    return 0;
}
