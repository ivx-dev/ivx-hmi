// How soon a service that did not answer is asked again, and that a change of the network is seen.
#include "Backoff.h"
#include "NetWatch.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <thread>

using namespace ivx::net;
namespace {
int failed = 0;
#define CHECK(x) ((x) ? void() : (void)(++failed, std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x)))

// 1, 2, 4 ... 32 s, then a minute for good; each with its jitter. CONTROL: the waits are not all the same.
void waits() {
    retryJitter = [] { return 1.0; };
    const int64_t want[] = {1000, 2000, 4000, 8000, 16000, 32000, 60000, 60000, 60000};
    for (int n = 1; n <= 9; ++n) CHECK(retryWaitMs(n) == want[n - 1]);
    CHECK(retryWait(1) == 1 && retryWait(7) == 60);
    retryJitter = randomJitter;
    std::set<int64_t> seen;
    for (int i = 0; i < 50; ++i) {
        const auto d = retryWaitMs(7);
        CHECK(d >= 48000 && d <= 72000);
        seen.insert(d);
    }
    CHECK(seen.size() > 1);
    for (int i = 0; i < 50; ++i) CHECK(retryWait(1) >= 1);
}

// In a network of its own (unshare -rn: no privilege, nothing of this machine's touched): nothing changed while
// nothing did; its loopback put up, it changed; asked again, it did not.
int inside() {
    NetWatch w;
    if (!w.watching()) return std::printf("no netlink socket\n"), 1;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (w.changed()) return std::printf("changed before any change\n"), 1;
    if (std::system("ip link set lo up") != 0) return std::printf("ip: no\n"), 2;
    bool seen = false;
    for (int i = 0; i < 100 && !(seen = w.changed()); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    if (!seen) return std::printf("the loopback came up, and nothing changed\n"), 1;
    if (w.changed()) return std::printf("changed again with no change\n"), 1;
    return 0;
}

void kernel(const char* self) {
    if (std::system("unshare -rn true >/dev/null 2>&1") != 0) {
        std::printf("SKIP kernel: no network namespace of its own here\n");
        return;
    }
    const int r = std::system(("IVX_NETWATCH_INSIDE=1 unshare -rn " + std::string(self)).c_str());
    if (WIFEXITED(r) && WEXITSTATUS(r) == 2) {
        std::printf("SKIP kernel: no ip command\n");
        return;
    }
    CHECK(WIFEXITED(r) && WEXITSTATUS(r) == 0);
}
}  // namespace

int main(int, char** argv) {
    if (std::getenv("IVX_NETWATCH_INSIDE")) return inside();
    waits();
    kernel(argv[0]);
    if (!failed) std::printf("PASS\n");
    return failed ? 1 : 0;
}
