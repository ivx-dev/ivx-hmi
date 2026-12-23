// The player's connection against a stand-in for mpd on a real socket, and the
// whole radio on both: what mpd hears word for word, and that nobody waits for it.
#include "Mpd.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::radio;
using Steady = std::chrono::steady_clock;
using std::chrono::milliseconds;

namespace {

long since(Steady::time_point t) { return long(std::chrono::duration_cast<milliseconds>(Steady::now() - t).count()); }

template <class F> bool within(int ms, F f) {
    for (const auto end = Steady::now() + milliseconds(ms); Steady::now() < end; std::this_thread::sleep_for(milliseconds(2)))
        if (f()) return true;
    return f();
}

// mpd as the radio sees it. `hung`: it takes commands and answers later, in order.
class FakeMpd {
public:
    explicit FakeMpd(std::string path, std::string greeting = "OK MPD 0.24.0\n")
        : path_(std::move(path)), greeting_(std::move(greeting)) {
        listener_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        path_.copy(a.sun_path, sizeof a.sun_path - 1);
        ::unlink(path_.c_str());
        CHECK(::bind(listener_, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 && ::listen(listener_, 4) == 0);
        thread_ = std::thread([this] { run(); });
    }
    ~FakeMpd() {
        gone_ = true;
        thread_.join();
        ::close(listener_);
        ::unlink(path_.c_str());
    }
    std::string heard() {
        const std::lock_guard lock(mutex_);
        return heard_;
    }
    void forget() {
        const std::lock_guard lock(mutex_);
        heard_.clear();
    }
    std::atomic<bool> hung = false, cut = false, refuse = false, forbid = false, playing = false;
    std::atomic<int> connections = 0;

private:
    void run() {
        while (!gone_) {
            pollfd p{listener_, POLLIN, 0};
            if (::poll(&p, 1, 5) != 1) continue;
            const int fd = ::accept(listener_, nullptr, nullptr);
            ++connections;
            (void)!::send(fd, greeting_.data(), greeting_.size(), MSG_NOSIGNAL);
            talk(fd);
            ::close(fd);
        }
    }
    void talk(int fd) {
        std::string in, answer;
        while (!gone_ && !cut.exchange(false)) {
            if (!hung && !answer.empty()) {
                // In two pieces: a line may arrive in halves.
                const auto half = answer.size() / 2;
                (void)!::send(fd, answer.data(), half, MSG_NOSIGNAL);
                std::this_thread::sleep_for(milliseconds(1));
                (void)!::send(fd, answer.data() + half, answer.size() - half, MSG_NOSIGNAL);
                answer.clear();
            }
            pollfd p{fd, POLLIN, 0};
            if (::poll(&p, 1, 2) != 1) continue;
            char b[4096];
            const auto n = ::read(fd, b, sizeof b);
            if (n <= 0) return;
            in.append(b, size_t(n));
            for (size_t end; (end = in.find('\n')) != in.npos; in.erase(0, end + 1)) answer += does(in.substr(0, end));
        }
    }
    std::string does(const std::string& c) {
        const std::lock_guard lock(mutex_);
        if (c == "command_list_begin") {
            status_ = false;
            ack_.clear();
            return {};
        }
        if (c == "command_list_end")
            return !ack_.empty() ? ack_
                   : !status_    ? "OK\n"
                   : playing     ? "volume: 100\nstate: play\nelapsed: " + std::to_string(++elapsed_) + ".5\nbitrate: 128\naudio: 44100:f:2\nOK\n"
                                 : "state: stop\nOK\n";
        heard_ += (heard_.empty() ? "" : "|") + c;
        if (c == "status") status_ = true;
        if (c == "stop") playing = false;
        if (c == "play 0") playing = true;
        if (c.rfind("add ", 0) == 0 && (refuse || forbid)) ack_ = forbid ? "ACK [4@2] {add} no permission\n" : "ACK [50@2] {add} no such\n";
        return {};
    }

    const std::string path_, greeting_;
    int listener_;
    std::atomic<bool> gone_ = false;
    std::mutex mutex_;
    std::string heard_, ack_;
    bool status_ = false;
    int elapsed_ = 0;
    std::thread thread_;
};

struct Said {
    std::mutex mutex;
    std::vector<Reading> all;
    void operator()(const Reading& r) {
        const std::lock_guard lock(mutex);
        all.push_back(r);
    }
    size_t count() {
        const std::lock_guard lock(mutex);
        return all.size();
    }
    Reading at(size_t i) {
        const std::lock_guard lock(mutex);
        return all.at(i);
    }
};

const std::string Path = [] {
    const char* dir = std::getenv("TEST_TMPDIR");
    // A socket's path has at most 107 characters: Bazel's folder may have more.
    std::string made = "/tmp/radio-XXXXXX";
    if (dir && std::string(dir).size() < 90) return std::string(dir) + "/mpd";
    CHECK(::mkdtemp(made.data()));
    return made + "/mpd";
}();

const char Play[] = "clearerror|clear|add \"http://x/a\"|play 0";

void words() {
    CHECK(quoted("http://x/a") == "\"http://x/a\"");
    CHECK(quoted("a\"b\\c") == "\"a\\\"b\\\\c\"");
    CHECK(quoted("\xc3\xbcn\xc3\xaf") == "\"\xc3\xbcn\xc3\xaf\"");
    for (const char* bad : {"a\nstop", "a\rb", "a\tb", "a\x7f" "b"}) CHECK(!quoted(bad));
    CHECK(!quoted(std::string("a\0b", 3)));
    std::puts("PASS an argument is quoted; a control character is refused");

    FakeMpd mpd(Path);
    Said said;
    Mpd player(Path, [&](const Reading& r) { said(r); });
    CHECK(player.play("http://x/a\nclear", 1) == Player::BadAddress);
    CHECK(player.play("http://x/a", 1) == Player::Sent);
    player.read(1);
    CHECK(within(2000, [&] { return said.count() == 1; }));
    const auto r = said.at(0);
    CHECK(r.what == Reading::Status && r.start == 1 && r.playing && r.decoding && !r.failed && !r.fresh && r.elapsed == 1.5);
    player.stop();
    player.read(1);
    CHECK(within(2000, [&] { return said.count() == 2; }));
    CHECK(!said.at(1).playing && !said.at(1).decoding && !said.at(1).elapsed);
    CHECK(mpd.heard() == std::string(Play) + "|status|stop|status" && mpd.connections == 1);
    std::puts("PASS mpd hears exactly the radio's commands, over one connection");

    mpd.refuse = true;
    player.play("http://x/a", 2);
    CHECK(within(2000, [&] { return said.count() == 3; }));
    CHECK(said.at(2).what == Reading::Status && said.at(2).failed && said.at(2).start == 2);
    mpd.forbid = true;
    player.play("http://x/a", 3);
    CHECK(within(2000, [&] { return said.count() == 4; }));
    CHECK(said.at(3).what == Reading::Refused && said.at(3).start == 3);
    std::puts("PASS a station mpd does not take, and a client it does not serve, are told apart");
}

void absent() {
    Said said;
    ::unlink(Path.c_str());
    Mpd player(Path, [&](const Reading& r) { said(r); });
    if (player.play("http://x/a", 1) == Player::Sent)  // it had not found out yet
        CHECK(within(2000, [&] { return said.count() == 1; }) && said.at(0).what == Reading::NotReachable && said.at(0).start == 1);
    CHECK(within(2000, [&] { return player.play("http://x/a", 2) == Player::NotReachable; }));
    player.stop();
    std::this_thread::sleep_for(milliseconds(200));  // it tries, and mpd is still away
    FakeMpd mpd(Path);
    mpd.playing = true;  // from before
    CHECK(within(3000, [&] { return !mpd.playing; }));
    CHECK(mpd.heard() == "stop");
    CHECK(player.play("http://x/a", 3) == Player::Sent);
    CHECK(within(2000, [&] { return mpd.playing.load(); }));
    std::puts("PASS no mpd: said at once; when it comes it is stopped first, and then plays");
}

void impostor() {
    FakeMpd other(Path, "HTTP/1.1 400\n");
    Said said;
    Mpd player(Path, [&](const Reading& r) { said(r); });
    CHECK(within(3000, [&] { return player.play("http://x/a", 1) == Player::NotReachable; }));
    CHECK(other.heard().empty());
    std::puts("PASS another program on its socket is not spoken to");
}

void stuck() {
    FakeMpd mpd(Path);
    Said said;
    {
        Mpd player(Path, [&](const Reading& r) { said(r); });
        player.play("http://x/a", 1);
        CHECK(within(2000, [&] { return mpd.playing.load(); }));
        mpd.hung = true;
        long worst = 0;
        for (int i = 0; i < 2; ++i) {  // 8 unanswered in all, the most it bears
            const auto t = Steady::now();
            player.read(1);
            player.stop();
            player.play("http://x/a", 1);
            worst = std::max(worst, since(t));
        }
        CHECK(worst < 50);
        // A stop reaches it, though it answers nothing.
        mpd.forget();
        player.stop();
        CHECK(within(1000, [&] { return !mpd.playing; }));
        CHECK(said.count() == 0);
        mpd.hung = false;
        CHECK(within(2000, [&] { return said.count() == 2; }));
        for (size_t i = 0; i < 2; ++i) CHECK(said.at(i).playing && !said.at(i).failed);  // each in its place
        std::printf("PASS a stuck mpd: nobody waits (%ld ms), a stop reaches it, late answers are told apart\n", worst);

        std::this_thread::sleep_for(milliseconds(1100));  // a connection that lasted
        mpd.hung = true;
        const int before = mpd.connections;
        for (int i = 0; i < 12; ++i) player.stop();
        CHECK(within(3000, [&] { return mpd.connections > before; }));
        std::this_thread::sleep_for(milliseconds(1500));
        CHECK(mpd.connections == before + 1);  // one, and not one after the other
        mpd.hung = false;
        player.read(1);
        CHECK(within(3000, [&] { return said.count() == 3; }) && said.at(2).fresh);
    }
    std::puts("PASS too much unanswered: a new connection");
}

void broken() {
    Said said;
    auto mpd = std::make_unique<FakeMpd>(Path);
    Mpd player(Path, [&](const Reading& r) { said(r); });
    player.play("http://x/a", 1);
    CHECK(within(2000, [&] { return mpd->playing.load(); }));
    std::this_thread::sleep_for(milliseconds(1100));  // a connection that lasted
    mpd->hung = true;
    player.read(1);
    CHECK(within(1000, [&] { return mpd->heard().find("|status") != std::string::npos; }));
    mpd->cut = true;
    mpd->hung = false;
    CHECK(within(2000, [&] { return said.count() == 1; }));
    CHECK(said.at(0).what == Reading::Status && said.at(0).start == 1 && said.at(0).playing && said.at(0).fresh);
    CHECK(mpd->connections == 2 && mpd->heard() == std::string(Play) + "|status|status");
    std::puts("PASS a broken connection: made again and asked again, the station not started again");

    std::this_thread::sleep_for(milliseconds(1100));
    mpd->hung = true;
    mpd->forget();
    player.play("http://x/a", 2);
    CHECK(within(1000, [&] { return mpd->heard() == Play; }));
    mpd->cut = true;
    mpd->hung = false;
    CHECK(within(2000, [&] { return mpd->connections == 3; }));
    player.read(2);
    CHECK(within(2000, [&] { return said.count() == 2; }) && said.at(1).start == 2 && said.at(1).fresh);
    CHECK(mpd->heard() == std::string(Play) + "|status");
    std::puts("PASS a start that broke its connection is not said again");

    std::this_thread::sleep_for(milliseconds(1100));
    mpd.reset();
    player.read(2);
    CHECK(within(2500, [&] { return said.count() == 3; }) && said.at(2).what == Reading::NotReachable && said.at(2).start == 2);
    std::puts("PASS mpd gone while it plays: said");
}

void stoppedThenGone() {
    Said said;
    auto mpd = std::make_unique<FakeMpd>(Path);
    Mpd player(Path, [&](const Reading& r) { said(r); });
    player.play("http://x/a", 1);
    CHECK(within(2000, [&] { return mpd->playing.load(); }));
    mpd->hung = true;
    player.read(1);
    player.stop();
    CHECK(within(1000, [&] { return !mpd->playing; }));
    mpd.reset();
    CHECK(within(3000, [&] { return player.play("http://x/a", 2) == Player::NotReachable; }));
    for (size_t i = 0; i < said.count(); ++i) CHECK(said.at(i).start == 2);
    std::puts("PASS mpd gone after a stop: nobody waits for that station, so nobody is told");
}

void farewell() {
    FakeMpd mpd(Path);
    {
        Mpd player(Path, [](const Reading&) {});
        player.play("http://x/a", 1);
        CHECK(within(2000, [&] { return mpd.playing.load(); }));
        player.stop();
    }
    CHECK(!mpd.playing);
    mpd.hung = true;
    const auto t = Steady::now();
    {
        Mpd player(Path, [](const Reading&) {});
        player.stop();
    }
    CHECK(since(t) < 700);
    std::puts("PASS the last stop is sent before it ends, and a stuck mpd does not keep it");
}

// The audio service pauses it: mpd must be silent within its 1 s, also when it is
// busy, twenty times.
void pauses() {
    struct Yes : Audio {
        Asked request() override { return {true, 1, Lease::Pending}; }
        bool renew(uint64_t) override { return true; }
        void release(uint64_t) override {}
        void intent(Intent) override {}
    } audio;
    FakeMpd mpd(Path);
    std::mutex mutex;
    std::vector<Reading> said;
    Mpd player(Path, [&](const Reading& r) {
        const std::lock_guard lock(mutex);
        said.push_back(r);
    });
    const auto from = Steady::now();
    Radio radio(player, audio, [&] { return since(from); }, [](const State&) {}, {{"a", "Station a", "http://x/a", ""}});
    const auto turn = [&] {
        std::vector<Reading> now;
        {
            const std::lock_guard lock(mutex);
            now.swap(said);
        }
        for (const auto& r : now) radio.heard(r);
    };
    radio.play("a");
    radio.decided({1, 1, Lease::Active, Notice::Granted});
    long worst = 0;
    for (uint64_t i = 1; i <= 20; ++i) {
        radio.tick();
        CHECK(within(2000, [&] { turn(); return radio.state().phase == Phase::Playing; }));
        mpd.hung = i % 2;
        const auto t = Steady::now();
        radio.decided({2 * i, 1, Lease::Suspended, Notice::LossTransient});
        CHECK(within(1000, [&] { return !mpd.playing; }));
        worst = std::max(worst, since(t));
        mpd.hung = false;
        radio.decided({2 * i + 1, 1, Lease::Active, Notice::Restored, false, true});
        CHECK(radio.state().phase == Phase::Starting);
    }
    std::printf("PASS paused by the car: mpd stopped after %ld ms at the most, 20 times\n", worst);
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    words();
    absent();
    impostor();
    stuck();
    broken();
    stoppedThenGone();
    farewell();
    pauses();
}
