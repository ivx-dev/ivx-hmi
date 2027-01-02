// dials-usb as the car runs it: two ptys for the boards, the program, and Theia to the port that the System UI has.
#include "dials/usb/Pty.hh"
#include "lib/DialPort.hh"
#include "TipcMux.hh"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <thread>

namespace system_dials {
void DialPort::init(DialPortState&) {}
void DialPort::handle_info(const char*, DialPortState&) {}
void DialPort::handle_cast(const DialMoved& m, DialPortState& s) { s.moved(m.move); }
}  // namespace system_dials

using namespace ivx::dial;
using system_dials::DialPort;
namespace fs = std::filesystem;

#define CHECK(what) do { if (!(what)) { std::printf("FAIL line %d: %s\n", __LINE__, #what); return 1; } } while (false)

static int64_t now() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static pid_t run(const char* program) {
    const pid_t pid = ::fork();
    if (pid) return pid;
    ::prctl(PR_SET_PDEATHSIG, SIGKILL);
    ::execl(program, program, nullptr);
    std::_Exit(127);
}

int main(int argc, char** argv) {
    CHECK(argc == 2);
    const auto home = fs::path(std::getenv("TEST_TMPDIR")) / "usb";
    fs::create_directories(home / "ports");
    std::mutex lock;
    std::string moves;  // one digit for each: DialMove's number
    DialPort port;
    port.state().moved = [&](system_dials_DialMove m) { std::lock_guard held(lock); moves += char('0' + m); };
    theia::runtime::TipcMux mux;
    auto* bound = mux.bind_node(port, DialPort::kTipcType, DialPort::kTipcInstance);
    CHECK(bound);
    mux.register_cast<system_dials_DialMoved>(bound, port);
    mux.start();
    port.start();

    const char *one = "dial-0200000000aa", *two = "dial-0200000000bb";
    PtyDial a(one, (home / "ports/ttyACM0").string(), 5), b(two, (home / "ports/ttyACM1").string(), 9);
    ::unsetenv("IVX_DIALS_USB_FROM");
    ::unsetenv("IVX_DIALS_USB_KEPT");
    const auto until = [&](auto done, int ms = 20000) {
        for (const auto end = now() + ms; now() < end; std::this_thread::sleep_for(std::chrono::milliseconds(2))) {
            a.run(now()), b.run(now());
            if (done()) return true;
        }
        return false;
    };
    const auto end = [](pid_t pid) {
        int how = 0;
        ::kill(pid, SIGTERM);
        ::waitpid(pid, &how, 0);
        return WIFEXITED(how) && !WEXITSTATUS(how);
    };
    const pid_t bare = run(argv[1]);  // told of no folder, it opens none
    const auto asked = [](const PtyDial& d) { return d.heard.find("\nhello\n") != std::string::npos; };  // a pty nobody has opened echoes, too
    CHECK(!until([&] { return asked(a) || asked(b); }, 1000));
    CHECK(end(bare));

    ::setenv("IVX_DIALS_USB_FROM", (home / "ports").c_str(), 1);
    ::setenv("IVX_DIALS_USB_KEPT", (home / "sides").c_str(), 1);
    const auto told = [&](const std::string& what) {
        return until([&] { std::lock_guard held(lock); return moves == what; });
    };
    const auto all = [&](PtyDial& d) { for (const auto kind : {Kind::Back, Kind::Pressed, Kind::Forward}) d.moved(kind, now()); };
    pid_t usb = run(argv[1]);
    CHECK(until([&] { return a.dial.face().title == "Press the left dial" && b.dial.face().title == "Press the left dial"; }));
    CHECK(asked(a) && asked(b));
    until([] { return false; }, 1000);  // a person reads
    b.moved(Kind::Pressed, now());
    CHECK(until([&] { return b.dial.face().side == Side::Left && a.dial.face().side == Side::Right; }));
    until([] { return false; }, 100);
    all(b);
    CHECK(told("123"));
    all(a);
    CHECK(told("123456"));
    CHECK(end(usb));

    a.start(uint32_t(now())), b.start(uint32_t(now()));  // what they show they have from this run
    usb = run(argv[1]);
    CHECK(until([&] { return b.dial.face().side == Side::Left && a.dial.face().side == Side::Right; }));
    until([] { return false; }, 1200);
    all(a);
    CHECK(told("123456456"));
    CHECK(end(usb));
    std::puts("PASS DIALS-USB-9 from two boards' ports by dials-usb and Theia to the System UI's port: six moves, and the sides are kept");
    std::fflush(stdout);
    port.stop("done");
    mux.stop();
    return 0;
}
