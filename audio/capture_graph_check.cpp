// The microphone's routes on a live graph, by hand and by audiod/wireplumber/check.py: Capture on CaptureGraph, told on stdin.
// A recorder is Nina's when its command line has the word "nina-ear" (in the car: when its process is her unit's).
//   ask | release | tap | mute on|off | ring | hangup | state
#include "CaptureGraph.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <poll.h>
#include <sstream>
#include <unistd.h>

using namespace ivx::audio;

struct Steady : Clock {
    Millis now() const override {
        return Millis(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    }
};

int main() {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    Steady clock;
    const auto at = [&] { return (unsigned long long)clock.now(); };
    CaptureGraph graph({{"nina", "nina.service"}}, clock, [&](const std::string& line) { std::printf("%llu note %s\n", at(), line.c_str()); },
                       [](uint64_t pid, uint32_t) {
                           std::ifstream file("/proc/" + std::to_string(pid) + "/cmdline");
                           const std::string all{std::istreambuf_iterator<char>(file), {}};
                           return all.find("nina-ear") == std::string::npos ? std::string() : std::string("nina.service");
                       });
    Capture capture({{{"nina", {Purpose::Wake}}}, {"nina"}, false, 500}, graph, clock, [&](const CaptureEvent& e) {
        std::printf("%llu %s %llu %d\n", at(), e.what == CaptureEvent::Granted ? "Granted" : "Ended", (unsigned long long)e.route, int(e.why));
    });
    graph.attach(capture);
    if (graph.fd() < 0) return 1;
    RouteId route = 0;
    for (std::string buffered;;) {
        pollfd ready[] = {{graph.fd(), POLLIN, 0}, {STDIN_FILENO, POLLIN, 0}};
        ::poll(ready, 2, 100);
        if (ready[0].revents) graph.dispatch();
        graph.tick();
        capture.tick();
        if (!ready[1].revents) continue;
        char chunk[256];
        const auto size = ::read(STDIN_FILENO, chunk, sizeof chunk);
        if (size <= 0) return 0;
        buffered.append(chunk, size_t(size));
        for (size_t end; (end = buffered.find('\n')) != std::string::npos; buffered.erase(0, end + 1)) {
            std::istringstream words(buffered.substr(0, end));
            std::string what, how;
            words >> what >> how;
            int why = 0;
            if (what == "ask") {
                const auto a = capture.request("nina", Purpose::Wake);
                if (a.route) route = a.route;
                why = int(a.why);
            }
            if (what == "release") capture.release("nina", route);
            if (what == "tap") why = int(capture.activated("nina"));
            if (what == "mute") capture.mute(how == "on");
            if (what == "ring") capture.call(CallPhase::Ringing, "a call");
            if (what == "hangup") capture.call(CallPhase::None);
            const auto& s = capture.state();
            std::printf("%llu done %s why=%d device=%d muted=%d hearing=%zu stuck=%d\n", at(), what.c_str(), why, s.device, s.muted, s.hearing.size(), s.stuck);
        }
    }
}
