// The player's connection against a stand-in for mpd on a real socket, and the
// whole radio on both: what mpd hears word for word, and that nobody waits for it.
#include "FakeMpd.h"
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
    void clear() {
        const std::lock_guard lock(mutex);
        all.clear();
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
    CHECK(within(2000, [&] { return player.plays() == std::set<std::string>{"mp3", "ogg", "oga"}; }));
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

// Playing, and every answer so far has come: what is owed from here on is what the test asks.
void answered(FakeMpd& mpd, Mpd& player, Said& said) {
    player.play("http://x/a", 1);
    player.read(1);
    CHECK(within(2000, [&] { return said.count() == 1; }) && mpd.playing);
    said.clear();
}

void lostStop() {
    FakeMpd mpd(Path);
    Said said;
    Mpd player(Path, [&](const Reading& r) { said(r); });
    answered(mpd, player, said);
    mpd.hung = true;
    for (int i = 0; i < 8; ++i) player.read(1);
    player.stop();  // one more than it bears: this connection is given up with the stop on it, unsaid
    CHECK(within(5000, [&] { return !mpd.playing; }));
    CHECK(said.count() == 0 && mpd.connections == 2);
    std::puts("PASS the stop that a given-up connection took with it is said on the next one");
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
        answered(mpd, player, said);
        mpd.hung = true;
        player.play("http://x/a", 1);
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
        CHECK(within(5000, [&] { return !mpd.playing; }));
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
    lostStop();
    impostor();
    stuck();
    broken();
    stoppedThenGone();
    farewell();
    pauses();
}
