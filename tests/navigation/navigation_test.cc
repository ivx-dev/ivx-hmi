// The navigation process (plugins/navigation), offline, of its stand-ins: navigation_test PROCESS CONFIG
//
// INF-T08 (IVX-INF, its table): "Issue searches A and B, finish A last, plan offline, then lose the fix | Only B can
// start a current preview. Zero unsolicited network calls. Expired fix stops guidance progression."
// INF-T09: "Reroute while a prompt waits for focus, then remove the remote display | Zero obsolete prompts or expired
// remote cues. Local guidance continues with the new route."
// VAL-IT33 (IVX-VAL): "Search and reroute offline, expire fix and invalidate queued guidance | No implicit network
// request, stale guidance or obsolete remote cue. Record available route coverage and provider limitations."
// And of 4.1: "A new query invalidates prior results." "A preview never starts guidance." "On lost fix suspend advancing
// progress and suppress invalid prompts. On reroute replace the route revision and invalidate older prompts."
#include "NodeRef.hh"
#include "TipcMux.hh"
#include "lib/NavigationPlugin.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <dirent.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

namespace rt = ::theia::runtime;
using namespace system_navigation;
using namespace system_ivx_plugin;

static int process = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); if (process > 0) kill(process, SIGKILL); std::_Exit(1); } } while (false)

struct Navigation { static constexpr const char* kNodeName = "navigation_plugin"; };
template <class Answer, class Request> static Answer ask(const Request& m) {
    rt::RemoteRef<Navigation, 0xD0495301u, 20u> navigation;
    for (int i = 0; i < 50 && !navigation.connect(100); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto r = rt::call<Answer>(navigation, m, 0, 1000);
    CHECK(r.tag == rt::CallTag::Reply);
    return r.reply;
}
template <size_t N> static void put(char (&to)[N], const std::string& from) { to[from.copy(to, N - 1)] = '\0'; }

static NavigationState now() { return ask<NavigationState>(NavigationNow{}); }
static PluginReason fix(double latitude, double longitude, uint32_t ms) {
    NavFix m{};
    m.latitude = latitude, m.longitude = longitude, m.accuracy_m = 5, m.lasts_ms = ms;
    return ask<NavigationAnswer>(m).reason;
}
static uint32_t search(const char* query) {
    NavSearch m{};
    put(m.query, query);
    CHECK(ask<NavigationAnswer>(m).reason == PLUGIN_OK);
    return now().query;
}
static PluginReason done(uint32_t query) { NavSearchDone m{}; m.query = query; return ask<NavigationAnswer>(m).reason; }
static PluginReason preview(const char* place) { NavPreviewAsk m{}; put(m.place, place); return ask<NavigationAnswer>(m).reason; }
static PluginReason start(uint32_t number) { NavStart m{}; m.preview = number; return ask<NavigationAnswer>(m).reason; }
static PluginReason remote(bool on, uint32_t ms) { NavRemote m{}; m.on = on, m.lasts_ms = ms; return ask<NavigationAnswer>(m).reason; }
static NavPromptAnswer prompt() { return ask<NavPromptAnswer>(NavPromptNext{}); }
static std::string results() {
    const auto s = now();
    std::string out;
    for (size_t i = 0; i < s.results_count; ++i) out += (i ? " " : "") + std::string(s.results[i].id);
    return out;
}

// Its sockets of the internet's families, bound or not, used or not: a call to anything outside would need one. Each of
// its sockets is taken over (pidfd_getfd: it is our child) and asked its family.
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
    CHECK(asked > 0);  // it has its TIPC sockets: so they were seen
    return n;
}

int main(int, char** argv) {
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    mux.start();
    setenv("THEIA_CONFIG", argv[2], 1);
    process = fork();
    if (!process) {
        execl(argv[1], argv[1], nullptr);
        std::_Exit(127);
    }
    using std::chrono::milliseconds;
    using std::this_thread::sleep_for;
    const auto guiding = NAV_GUIDING, previewing = NAV_PREVIEW;
    const auto valid = NAV_FIX_VALID, expired = NAV_FIX_EXPIRED;
    CHECK(now().phase == NAV_BROWSING && now().fix == NAV_FIX_NONE);

    // ---- INF-T08. A at the bakery, B at the library; B answered first, A last.
    CHECK(fix(59.9110, 10.7300, 30000) == PLUGIN_OK && now().fix == valid);
    const uint32_t a = search("bakery"), b = search("library");
    CHECK(b == a + 1 && results() == "" && !now().found);
    CHECK(done(a) == PLUGIN_REFUSED && results() == "" && !now().found);  // A answered while B is asked: overtaken
    CHECK(done(b) == PLUGIN_OK && results() == "library");
    CHECK(done(a) == PLUGIN_REFUSED && results() == "library" && std::string(now().searched) == "library");
    CHECK(preview("bakery") == PLUGIN_NO_SUCH);  // A's place: not of the current question
    CHECK(preview("library") == PLUGIN_OK);
    auto s = now();
    CHECK(s.phase == previewing && s.route_revision == 0 && !s.has_next && std::string(s.destination) == "library");
    CHECK(s.distance_m > 990 && s.distance_m < 1010 && std::string(s.data_version) == "stand-in 1");  // planned here, offline
    CHECK(prompt().reason == PLUGIN_NO_SUCH);  // a preview guides nothing
    std::puts("PASS INF-T08 searches A and B, A finished last: only B's place can start a current preview; a preview guides nothing");

    CHECK(start(s.preview) == PLUGIN_OK && start(s.preview) == PLUGIN_NO_SUCH);
    CHECK(now().phase == guiding && now().route_revision == 1);
    CHECK(fix(59.9150, 10.7300, 30000) == PLUGIN_OK);
    const auto went = now().travelled_m;
    CHECK(went > 430 && went < 460);
    CHECK(fix(59.9185, 10.7300, 500) == PLUGIN_OK);  // some 165 m before it: its prompt waits
    const auto close = now().travelled_m;
    sleep_for(milliseconds(800));  // and the fix is lost
    s = now();
    CHECK(s.fix == expired && s.phase == guiding && s.travelled_m == close);
    CHECK(prompt().reason == PLUGIN_NO_SUCH);  // suppressed: nothing is said of a place it does not know it is at
    sleep_for(milliseconds(300));
    CHECK(now().travelled_m == close && now().fix == expired);
    CHECK(preview("library") == PLUGIN_REFUSED);  // no origin
    CHECK(networked(process) == 0);
    std::puts("PASS INF-T08 the fix expires: guidance does not progress and its prompt is not given; zero network sockets in the process");

    // ---- INF-T09. To the bakery: along the first road, left onto Northway.
    CHECK(ask<NavigationAnswer>(NavStop{}).reason == PLUGIN_OK && now().phase == NAV_BROWSING);
    CHECK(fix(59.9110, 10.7300, 30000) == PLUGIN_OK && done(search("bakery")) == PLUGIN_OK && preview("bakery") == PLUGIN_OK);
    CHECK(start(now().preview) == PLUGIN_OK);
    const uint32_t first = now().route_revision;
    CHECK(remote(true, 30000) == PLUGIN_OK && now().remote && now().remote_cue.turn == NAV_LEFT);
    CHECK(fix(59.9110, 10.7575, 30000) == PLUGIN_OK);  // some 140 m before the turn: its prompt waits for the focus
    s = now();
    CHECK(s.next.turn == NAV_LEFT && s.next.at_m - s.travelled_m < 200);
    CHECK(ask<NavigationAnswer>(NavReroute{}).reason == PLUGIN_OK);  // while it waits
    s = now();
    CHECK(s.route_revision == first + 1 && s.travelled_m == 0 && s.phase == guiding);
    const auto given = prompt();  // the focus comes
    CHECK(given.reason == PLUGIN_OK && given.prompt.route_revision == s.route_revision && given.prompt.turn == NAV_LEFT);
    CHECK(prompt().reason == PLUGIN_NO_SUCH);  // the old route's prompt is not there; and one given is given once
    std::puts("PASS INF-T09 rerouted while a prompt waits for the focus: zero obsolete prompts, only the new route's");

    CHECK(remote(false, 0) == PLUGIN_OK && !now().remote && !now().has_remote_cue);
    CHECK(fix(59.9130, 10.7600, 30000) == PLUGIN_OK);  // past the turn, onto Northway
    s = now();
    CHECK(s.phase == guiding && s.route_revision == first + 1 && s.travelled_m > 300 && s.next.turn == NAV_ARRIVE);
    CHECK(remote(true, 300) == PLUGIN_OK && now().remote);
    sleep_for(milliseconds(600));
    s = now();
    CHECK(!s.remote && !s.has_remote_cue && s.phase == guiding && s.has_next);
    std::puts("PASS INF-T09 the remote display removed, or its cue expired: no remote cue, and local guidance goes on with the new route");

    CHECK(fix(59.9299, 10.7600, 30000) == PLUGIN_OK && now().phase == NAV_ARRIVED && prompt().reason == PLUGIN_NO_SUCH);
    std::puts("PASS NV-01 there: arrived, and nothing more is said");

    const auto same = now().stamp.revision;
    CHECK(fix(91, 10, 1000) == PLUGIN_INVALID && fix(59, 181, 1000) == PLUGIN_INVALID && fix(59, 10, 0) == PLUGIN_INVALID);
    CHECK(fix(59, 10, 60001) == PLUGIN_INVALID && remote(true, 0) == PLUGIN_INVALID && done(999) == PLUGIN_REFUSED);
    CHECK(preview("nowhere") == PLUGIN_NO_SUCH && start(0) == PLUGIN_NO_SUCH && ask<NavigationAnswer>(NavReroute{}).reason == PLUGIN_NO_SUCH);
    CHECK(now().stamp.revision == same);
    std::puts("PASS NV-02 a fix out of the world or of its limits, a search not asked, a place not found: no, and nothing changes");

    // ---- VAL-IT33. All at once, offline: a search, a route, a remote display, a prompt waiting for the focus; a reroute;
    // then the fix expires. To the bakery again: along the first road, left onto Northway.
    CHECK(ask<NavigationAnswer>(NavStop{}).reason == PLUGIN_OK);
    CHECK(fix(59.9110, 10.7300, 30000) == PLUGIN_OK && done(search("bakery")) == PLUGIN_OK && preview("bakery") == PLUGIN_OK);
    CHECK(start(now().preview) == PLUGIN_OK && remote(true, 30000) == PLUGIN_OK);
    CHECK(fix(59.9110, 10.7575, 30000) == PLUGIN_OK);  // some 140 m before the turn: its prompt waits for the focus
    CHECK(ask<NavigationAnswer>(NavReroute{}).reason == PLUGIN_OK);  // offline, while it waits
    s = now();
    const uint32_t rerouted = s.route_revision;
    CHECK(s.has_remote_cue && s.remote_cue.turn == NAV_LEFT && s.remote_cue.at_m == s.next.at_m);  // the new route's cue
    CHECK(fix(59.9110, 10.7580, 400) == PLUGIN_OK);
    const auto last = now().travelled_m;
    sleep_for(milliseconds(700));  // the fix expires
    s = now();
    CHECK(s.fix == expired && s.phase == guiding && s.travelled_m == last);
    CHECK(prompt().reason == PLUGIN_NO_SUCH);  // the queued guidance is gone
    CHECK(!s.has_remote_cue && !s.remote);    // and no cue of a place it does not know it is at
    sleep_for(milliseconds(300));
    CHECK(now().travelled_m == last && !now().has_remote_cue);
    CHECK(networked(process) == 0);
    CHECK(fix(59.9110, 10.7585, 30000) == PLUGIN_OK);  // the fix again: local guidance and the cue go on, of the new route
    s = now();
    CHECK(s.route_revision == rerouted && s.travelled_m > last && s.has_remote_cue && s.remote_cue.turn == NAV_LEFT);
    const auto again = prompt();
    CHECK(again.reason == PLUGIN_OK && again.prompt.route_revision == rerouted);
    std::puts("PASS VAL-IT33 search and reroute offline, the fix expired: no network socket, the queued prompt gone, no remote cue; with the fix again the new route goes on");

    // NV-03 (IVX-AUD, AUD-T20: a stale prompt is discarded): a prompt that waited for the focus past its time is gone, and
    // a fix after it, the manoeuvre still ahead, does not make it again: only one lost to the fix alone is made again.
    CHECK(fix(59.9110, 10.7590, 30000) == PLUGIN_OK && ask<NavigationAnswer>(NavReroute{}).reason == PLUGIN_OK);
    CHECK(now().route_revision == rerouted + 1 && now().has_next && now().next.turn == NAV_LEFT);  // its prompt made, waiting
    sleep_for(milliseconds(10300));  // its 10 s pass, the focus never came
    CHECK(fix(59.9110, 10.7592, 30000) == PLUGIN_OK && now().has_next && now().next.turn == NAV_LEFT);
    CHECK(prompt().reason == PLUGIN_NO_SUCH);
    std::puts("PASS NV-03 a prompt that waited past its time is gone for good, also with a fix after it");

    // What it covers and what it cannot, recorded from its own answers: the places its search finds, the data it plans with.
    double south = 90, north = -90, west = 180, east = -180;
    int places = 0;
    for (const char* q : {"harbour", "station", "bakery", "library", "school"}) {
        CHECK(done(search(q)) == PLUGIN_OK);
        const auto r = now();
        CHECK(r.results_count == 1);
        ++places;
        south = std::min(south, r.results[0].latitude), north = std::max(north, r.results[0].latitude);
        west = std::min(west, r.results[0].longitude), east = std::max(east, r.results[0].longitude);
    }
    std::printf("RECORD VAL-IT33 coverage: %d places, %.4f-%.4f N, %.4f-%.4f E; data '%s'; limits: the stand-in's (README.md, "
                "'Coverage and limits'): invented places, two straight legs, 50 km/h, no traffic, no map, offline only\n",
                places, south, north, west, east, now().data_version);

    kill(process, SIGKILL);
    waitpid(process, nullptr, 0);
    std::fflush(stdout);
    return 0;
}
