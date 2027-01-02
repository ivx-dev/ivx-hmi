// The car's two dials (system-ui/Dials.h, IVX-HMI 20.8), the whole way: what a keyboard's device gives, dials-standin, Theia,
// the System UI's port. The window has no keyboard here.
#include "Shell.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTest>
#include <QThread>
#include <QtQml/qqmlextensionplugin.h>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

#define CHECK(condition) do { if (!(condition)) { qCritical() << "Failed at" << __LINE__ << #condition; return 1; } } while (false)

// A device of the machine that this test runs on: a touch screen made there is the desk's, and a mouse taken is the person's.
static bool touchesTheDesk(pid_t pid) {
    std::error_code gone;
    for (const auto& fd : std::filesystem::directory_iterator("/proc/" + std::to_string(pid) + "/fd", gone)) {
        const auto to = std::filesystem::read_symlink(fd.path(), gone).string();
        if (to.rfind("/dev/input", 0) == 0 || to.rfind("/dev/uinput", 0) == 0) {
            qCritical("the stand-in has %s of this machine open", to.c_str());
            return true;
        }
    }
    return bool(gone);
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    QGuiApplication app(argc, argv);
    CHECK(argc == 13);
    const auto folder = qEnvironmentVariable("TEST_TMPDIR") + "/input";
    const auto device = (folder + "/event0").toLocal8Bit();
    QDir().mkpath(folder);
    int keyboard = -1;
    const auto plug = [&] { return !::mkfifo(device, 0600) && (keyboard = ::open(device, O_RDWR | O_NONBLOCK | O_CLOEXEC)) >= 0; };
    CHECK(plug());
    ivx::ui::Shell shell;
    auto& host = shell.host;
    QList<ivx::experience::Decision> made;
    QObject::connect(&host, &ivx::ui::PresentationHost::decided, [&](const auto& d) { made << d; });
    shell.core.useNodes(ivx::makePluginNodes());
    shell.dialScreens.use(ivx::makeDialLink());
    int moves = 0;
    QObject::connect(&shell.dialScreens, &ivx::ui::DialScreens::moved, [&] { ++moves; });
    shell.core.discoverPlugins({}, [] { return ivx::Platform{}; });
    CHECK(shell.load() && QTest::qWaitForWindowExposed(shell.window));
    const auto touch = (folder + "/../fingers").toLocal8Bit();  // the touch screen's place: a pipe
    int fingers = -1;
    CHECK(!::mkfifo(touch, 0600) && (fingers = ::open(touch, O_RDWR | O_NONBLOCK | O_CLOEXEC)) >= 0);
    qunsetenv("IVX_DIALS_STANDIN_FROM");
    qunsetenv("IVX_DIALS_STANDIN_FINGERS");
    if (const pid_t bare = fork(); !bare) {  // told of no device, it opens none
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        qunsetenv("LD_LIBRARY_PATH");
        execl(argv[12], argv[12], nullptr);
        std::_Exit(127);
    } else {
        QTest::qWait(700);
        const bool bad = touchesTheDesk(bare);
        ::kill(bare, SIGKILL);
        ::waitpid(bare, nullptr, 0);
        CHECK(!bad);
    }
    const pid_t standin = fork();
    if (!standin) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        qputenv("IVX_DIALS_STANDIN_FROM", folder.toLocal8Bit());
        qputenv("IVX_DIALS_STANDIN_FINGERS", touch);
        qunsetenv("LD_LIBRARY_PATH");
        execl(argv[12], argv[12], nullptr);
        std::_Exit(127);
    }
    const auto wait = [](auto condition) { return QTest::qWaitFor(condition, 4000); };
    const auto give = [&](int code, int value) {  // 1 down, 2 still down, 0 up
        input_event e[2]{};
        e[0].type = EV_KEY, e[0].code = code, e[0].value = value;
        return ::write(keyboard, e, sizeof e) == sizeof e;
    };
    const auto key = [&](int code) {  // and the move has been made
        const int before = moves;
        if (!give(code, 1) || !give(code, 0) || !QTest::qWaitFor([&] { return moves > before; }, 10000) || moves != before + 1)
            qFatal("key %d: %d moves", code, moves - before);
    };
    const auto LeftBack = KEY_F1, Left = KEY_F2, LeftForward = KEY_F3, RightBack = KEY_F5, Right = KEY_F6, RightForward = KEY_F7;
    const auto active = [&](const char* what) { return wait([&] { return host.active() == what && host.pending().isEmpty(); }); };

    for (int i = 1; i < 10; i += 3) CHECK(shell.discover(argv[i], argv[i + 1], argv[i + 2]));  // cards/: three on Home
    CHECK(wait([&] { return host.card("one") && host.card("two") && host.card("three"); }));
    auto* mark = shell.item("home.mark");
    auto* page = shell.item("home.page");
    const auto on = [&](const char* id) {
        auto* card = host.card(id);
        const auto top = mark->y() - page->property("contentY").toReal();
        return mark->isVisible() && host.marked() == card && mark->position() == card->position() && mark->size() == card->size() &&
               top >= 0 && top + mark->height() <= page->height();
    };

    CHECK(!mark->isVisible());
    key(Left);
    CHECK(made.isEmpty());
    CHECK(!touchesTheDesk(standin));
    const auto swipe = [&](int code) {  // how far each finger went, of what the touch screen would say
        input_event e[64];
        while (::read(fingers, e, sizeof e) > 0) {}
        int slot = 0, first[2] = {-1, -1}, last[2] = {-1, -1}, down = 0, up = 0;
        give(code, 1), give(code, 0);
        QTest::qWaitFor([&] {
            for (ssize_t n; (n = ::read(fingers, e, sizeof e)) > 0;)
                for (size_t i = 0; i < size_t(n) / sizeof *e; ++i) {
                    if (e[i].type == EV_ABS && e[i].code == ABS_MT_SLOT) slot = e[i].value;
                    if (e[i].type == EV_ABS && e[i].code == ABS_MT_TRACKING_ID) ++(e[i].value < 0 ? up : down);
                    if (e[i].type == EV_ABS && e[i].code == ABS_MT_POSITION_X) {
                        if (first[slot] < 0) first[slot] = e[i].value;
                        last[slot] = e[i].value;
                    }
                }
            return up == 2;
        }, 4000);
        return down == 2 && up == 2 && last[0] - first[0] == last[1] - first[1] ? last[0] - first[0] : 0;
    };
    CHECK(swipe(KEY_F9) == 140);
    CHECK(swipe(KEY_F8) == -140);
    std::puts("PASS DIAL-00 F9 and F8 are two fingers side by side; no device of this machine is opened, named or not");
    key(RightForward);
    CHECK(on("one"));
    key(RightBack);
    CHECK(on("one"));
    for (int i = 0; i < 2; ++i) key(RightForward);
    CHECK(on("three") && page->property("contentY").toReal() > 0);
    key(RightForward);
    CHECK(on("three"));
    key(RightBack);
    CHECK(on("two") && made.isEmpty());
    if (const auto out = qEnvironmentVariable("OUT"); !out.isEmpty()) {
        QTest::qWait(50);
        shell.window->grabWindow().save(out + "/dials-mark.png");
    }
    std::puts("PASS DIAL-01 Home: the right dial moves a mark from card to card, the page follows, nothing is asked of the record");

    key(Left);
    CHECK(active("two.full") && !mark->isVisible());
    key(Left);
    CHECK(active("") && host.stack().size() == 1);
    CHECK(wait([&] { return on("two"); }));
    key(Right);
    CHECK(!mark->isVisible());
    key(Left);
    QTest::qWait(100);
    CHECK(host.mode() == "home");
    key(RightForward);
    CHECK(on("one"));
    QTest::mouseClick(shell.window, Qt::LeftButton, {}, {5, 390});
    CHECK(!mark->isVisible());
    std::puts("PASS DIAL-02 the left dial expands the marked card and docks it; pressed right or touched, the mark goes");

    key(RightForward);
    key(Left);
    CHECK(active("one.full"));
    key(RightForward);
    CHECK(active("two.full"));
    key(RightForward);
    CHECK(active(""));
    key(RightBack);
    key(Left);
    CHECK(active("one.full"));
    key(RightBack);
    CHECK(active(""));
    CHECK(host.stack().size() == 2);
    key(Left);
    CHECK(active("one.full"));
    key(Right);
    CHECK(active("") && host.stack().size() == 1 && host.stack()[0].toMap()["feature"] == "two");
    CHECK(shell.core.state("one") == ivx::Registry::State::Active);
    std::puts("PASS DIAL-03 a card is up: the right dial goes through the open ones to Home, and closes; nothing is stopped");

    const auto gain = [&] { return qRound(shell.audio.baseGain() * 100); };
    const int before = gain();
    key(LeftBack);
    CHECK(wait([&] { return gain() == before - 5; }));
    key(LeftForward);
    CHECK(wait([&] { return gain() == before; }));
    key(Left);
    CHECK(active("one.full"));
    key(LeftForward);
    CHECK(wait([&] { return gain() == before + 5; }) && host.active() == "one.full");
    std::puts("PASS DIAL-04 the left dial is the volume, on Home and with a card up");

    const auto turned = made.size();
    const int before5 = moves;
    CHECK(give(KEY_LEFTCTRL, 1) && give(RightForward, 1) && give(RightForward, 0) && give(KEY_LEFTCTRL, 0));
    for (const int other : {KEY_F4, KEY_RIGHT, KEY_A}) CHECK(give(other, 1) && give(other, 0));
    CHECK(give(Right, 2) && give(Right, 0));
    key(LeftBack);  // the first that counts, after all these
    CHECK(moves == before5 + 1 && give(LeftForward, 1) && give(LeftForward, 2) && give(LeftForward, 0));
    CHECK(wait([&] { return moves == before5 + 3; }));
    key(LeftBack);
    CHECK(wait([&] { return gain() == before + 5; }));
    CHECK(made.size() == turned && host.active() == "one.full");
    shell.experience->call(true);
    for (const auto k : {Left, Right, RightBack, RightForward}) key(k);
    QTest::qWait(100);
    CHECK(made.size() == turned && host.active() == "one.full");
    key(LeftBack);
    CHECK(wait([&] { return gain() == before; }));
    shell.experience->call(false);
    std::puts("PASS DIAL-05 no other key is taken, a held one turns on and presses once; in a call only the volume is there");

    uint64_t now = 1000;  // another L8, with a clock of the test's
    auto l8 = std::make_unique<ivx::experience::Reference>([&] { return now; });
    shell.dropExperience();
    host.rebind(*l8);
    shell.experience = std::move(l8);
    CHECK(active("") && host.stack().isEmpty());
    key(Right);  // the mark is where it was
    key(RightForward);
    key(Left);
    CHECK(active("one.full"));
    for (int i = 0; i < 2; ++i) {
        now += 179000;
        key(LeftBack);
        shell.experience->tick();
        QTest::qWait(50);
        CHECK(host.active() == "one.full");
    }
    now += 181000;
    shell.experience->tick();
    CHECK(active("") && host.stack().size() == 1);
    std::puts("PASS DIAL-06 a turn is a use of the card: its three minutes start anew");

    // HMI-T04: "Switch during active rotation": "No detent applied to unintended capability".
    // EXP-T32: "L8 restart mid-card or gesture": "New epoch, snapshot reconciliation, no stale card/input".
    int asks = 0;
    const auto claim = [&](const char* id) {
        shell.experience->claim({"asked", uint64_t(++asks), host.projection().epoch, id, "tool", "asked", false});
        return active((std::string(id) + ".full").c_str());
    };
    const auto home = [&] {
        host.home("system");
        return active("");
    };
    // As it is without this: the notch after her card came up turns her card away.
    key(RightForward);
    CHECK(claim("two"));
    key(RightForward);
    CHECK(!active("two.full") && home());
    qint64 t = 0;
    shell.dials.restBetween(400, [&] { return t; });
    const auto notch = [&](int code) { t += 100; key(code); QTest::qWait(30); };
    notch(RightForward);
    CHECK(claim("two"));
    for (const auto k : {RightForward, RightForward, RightBack, Right, Left, RightForward}) notch(k);
    CHECK(host.active() == "two.full" && host.stack().size() >= 1);
    const auto loud = gain();
    notch(LeftForward);  // the volume is the volume
    CHECK(wait([&] { return gain() == loud + 5; }) && host.active() == "two.full");
    t += 400;
    notch(RightForward);  // it has rested: now it is meant
    CHECK(wait([&] { return host.active() != "two.full"; }) && home());
    // One's own turn through the cards is no such change.
    t += 400;
    CHECK(claim("one") && home() && claim("two") && home() && host.stack().size() == 2);
    t += 400;
    CHECK(claim("two"));
    t += 400;
    notch(RightForward);
    CHECK(active("one.full"));
    notch(RightForward);
    CHECK(active(""));
    // A call that ends while the hand turns.
    CHECK(claim("two"));
    t += 400;
    shell.experience->call(true);
    notch(RightForward);
    shell.experience->call(false);
    notch(RightForward);
    CHECK(host.active() == "two.full");
    // Another L8 comes while a card is up and the hand turns: its own session, Home, and the rest of the turn moves nothing.
    t += 400;
    notch(RightBack);
    CHECK(wait([&] { return host.active() != "two.full"; }) && claim("two"));
    t += 400;
    const auto old = host.projection().epoch;
    const auto was = host.projection().record;
    key(LeftBack);
    t += 400;
    CHECK(home());
    t += 400;
    notch(RightForward);
    auto* const at = host.marked();
    CHECK(at && at != host.card("one"));  // there is one before it
    auto next = std::make_unique<ivx::experience::Reference>([&] { return now; });
    shell.dropExperience();
    host.rebind(*next);
    shell.experience = std::move(next);
    notch(RightBack);
    CHECK(active("") && host.projection().epoch != old && host.stack().isEmpty() && host.marked() == at);
    CHECK(shell.experience->submit({1, "launcher", ivx::experience::IntentKind::Select, "two.full", true, old, was}).status == ivx::experience::DecisionStatus::Denied);
    t += 400;
    notch(RightBack);
    CHECK(host.marked() != at && active(""));
    std::puts("PASS HMI-T04 EXP-T32 the screen changes under a turning hand, or L8 starts anew: the rest of the turn is for nothing");

    // The System UI stands still: what was turned meanwhile waits here, in Theia's hands, and is too old when its turn comes.
    const auto stands = gain();
    const int waited = moves;
    for (int i = 0; i < 3; ++i) CHECK(give(LeftForward, 1) && give(LeftForward, 0));
    QThread::msleep(700);
    CHECK(moves == waited);
    CHECK(wait([&] { return moves == waited + 3; }));
    key(LeftBack);  // and a fresh one is what it was
    CHECK(wait([&] { return gain() == stands - 5; }));
    QTest::qWait(100);
    CHECK(gain() == stands - 5);
    shell.dials.told(ivx::Dial::LeftForward, 0);  // without a time
    QTest::qWait(100);
    CHECK(gain() == stands - 5);
    std::puts("PASS DIAL-08 what waited while the System UI stood still is for nothing; the next turn counts");

    ::close(keyboard);
    CHECK(QFile::remove(device) && plug());
    key(RightForward);
    std::puts("PASS DIAL-07 a keyboard that is plugged in later is read too");
    return 0;
}
