// The car's two dials on USB and the System UI (system-ui/DialScreens.h), the whole way in both directions: two boards' own logic
// over ptys, dials-usb, Theia, IVI Core's port. What the dials show, and what the car's screen says of them.
#include "dials/usb/Pty.hh"
#include "Shell.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <csignal>
#include <cstdio>
#include <ctime>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

#define CHECK(...) do { if (!(__VA_ARGS__)) { qCritical() << "Failed at" << __LINE__ << #__VA_ARGS__; return 1; } } while (false)

using ivx::dial::Kind;
using ivx::dial::PtyDial;
using ivx::dial::Side;
using ivx::dial::Value;

static int64_t now() {
    timespec t{};
    clock_gettime(CLOCK_BOOTTIME, &t);
    return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    QGuiApplication app(argc, argv);
    CHECK(argc == 13);
    const auto home = qEnvironmentVariable("TEST_TMPDIR") + "/usb";
    QDir().mkpath(home + "/ports");
    ivx::ui::Shell shell;
    auto& host = shell.host;
    shell.core.useNodes(ivx::makePluginNodes());
    shell.dialScreens.use(ivx::makeDialLink());
    shell.core.discoverPlugins({}, [] { return ivx::Platform{}; });
    int moves = 0, asked = 0;
    QObject::connect(&shell.dialScreens, &ivx::ui::DialScreens::moved, [&] { ++moves; });
    CHECK(shell.load() && QTest::qWaitForWindowExposed(shell.window));
    for (int i = 1; i < 10; i += 3) CHECK(shell.discover(argv[i], argv[i + 1], argv[i + 2]));  // cards/: three on Home
    CHECK(QTest::qWaitFor([&] { return host.card("one") && host.card("two") && host.card("three"); }));

    const char *first = "dial-0200000000aa", *second = "dial-0200000000bb";
    auto a = std::make_unique<PtyDial>(first, (home + "/ports/ttyACM0").toStdString(), 5);
    auto b = std::make_unique<PtyDial>(second, (home + "/ports/ttyACM1").toStdString(), 9);
    const auto until = [&](auto done, int ms = 8000) {
        for (const auto end = now() + ms; now() < end; QTest::qWait(2)) {
            for (auto* d : {a.get(), b.get()})
                if (d) d->run(now());
            if (done()) return true;
        }
        return false;
    };
    const auto pass = [&](int ms) { until([] { return false; }, ms); };
    const auto run = [&] {
        const pid_t pid = fork();
        if (pid) return pid;
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        qputenv("IVX_DIALS_USB_FROM", (home + "/ports").toLocal8Bit());
        qputenv("IVX_DIALS_USB_KEPT", (home + "/sides").toLocal8Bit());
        qunsetenv("LD_LIBRARY_PATH");
        execl(argv[12], argv[12], nullptr);
        std::_Exit(127);
    };
    const auto end = [](pid_t pid) {
        ::kill(pid, SIGKILL);  // as a fault ends it: it says nothing more
        ::waitpid(pid, nullptr, 0);
    };
    auto* notice = shell.item("dials.notice");
    CHECK(notice);
    const auto says = [&](const char* what) {
        return notice->isVisible() && shell.item("dials.text")->property("text").toString() == QString::fromUtf8(what);
    };
    const auto lit = [&](const char* which) { return shell.item(which)->property("lit").toBool(); };
    const auto picture = [&](const char* name) {
        if (const auto out = qEnvironmentVariable("OUT"); !out.isEmpty()) shell.window->grabWindow().save(out + "/" + name + ".png");
    };
    QObject::connect(&shell.dialScreens, &ivx::ui::DialScreens::askChanged, [&] { ++asked; });
    const auto shows = [](const PtyDial& d, const char* title, const char* words) { return d.dial.face().title == title && d.dial.face().words == words; };

    pass(500);
    CHECK(!notice->isVisible());  // no reader: no line
    pid_t usb = run();
    CHECK(until([&] { return says("Press the left dial."); }));
    CHECK(lit("dials.left") && !lit("dials.right"));
    const auto middle = shell.item("application");
    CHECK(QRectF(0, 0, middle->width(), middle->height()).contains(notice->mapRectToItem(middle, notice->boundingRect())));
    CHECK(until([&] { return shows(*a, "Press the left dial", "") && shows(*b, "Press the left dial", ""); }));
    picture("dials-question-night");
    shell.appearance.choose("light");
    pass(900);
    picture("dials-question-day");
    CHECK(until([&] { return a->dial.face().day && b->dial.face().day; }));
    for (auto* d : {a.get(), b.get()}) d->moved(Kind::Forward, now());  // a turn is no answer
    pass(1500);
    CHECK(says("Press the left dial.") && moves == 0 && asked == 1);  // said each second, and no more than that on the screen
    std::puts("PASS DIAL-20 two dials that are not known: the car's screen asks to press the left one, by day and by night; a turn is no answer");

    b->moved(Kind::Pressed, now());
    CHECK(until([&] { return says("Thank you. Left and right are known now."); }));
    CHECK(lit("dials.left") && lit("dials.right") && moves == 0 && host.active() == "");  // the answer is no move
    CHECK(until([&] { return !notice->isVisible(); }));
    CHECK(b->dial.face().side == Side::Left && a->dial.face().side == Side::Right);
    std::puts("PASS DIAL-21 the left one is pressed: it is said for a moment which is known, and the line goes");

    auto &left = *b, &right = *a;
    const auto gain = [&] { return qRound(shell.audio.baseGain() * 100); };
    const auto volume = [&] { return shows(left, "Volume", (QByteArray::number(gain()) + " %").constData()) && left.dial.face().value == Value{gain() * 100, 0, 10000}; };
    CHECK(until(volume) && left.dial.face().turns);
    CHECK(until([&] { return shows(right, "Cards", ""); }) && right.dial.face().turns && !right.dial.face().value);
    const int before = gain();
    left.moved(Kind::Back, now());
    CHECK(until([&] { return gain() == before - 5 && volume(); }));
    shell.audio.setMute(true);
    CHECK(until([&] { return shows(left, "Volume", "Muted"); }) && left.dial.face().value == Value{gain() * 100, 0, 10000});
    shell.audio.setMute(false);
    CHECK(until(volume));
    const auto name = [&](const char* id) { return shell.features.snapshot().find(id)->name.toUtf8(); };
    right.moved(Kind::Forward, now());
    CHECK(until([&] { return host.markedAt().width() > 0 && shows(right, "Cards", name("one")); }));
    right.moved(Kind::Forward, now());
    CHECK(until([&] { return shows(right, "Cards", name("two")); }));
    left.moved(Kind::Pressed, now());
    CHECK(until([&] { return host.active() == "two.full" && shows(right, "Open cards", name("two")); }));
    shell.experience->call(true);
    CHECK(until([&] { return shows(right, "", "") && !right.dial.face().turns; }) && volume());  // in a call only the volume
    shell.experience->call(false);
    CHECK(until([&] { return shows(right, "Open cards", name("two")); }));
    host.home("system");
    CHECK(until([&] { return host.active() == "" && shows(right, "Cards", name("two")); }));
    std::puts("PASS DIAL-22 each dial shows what a turn of it is for: the volume or Muted, the marked card, the open one, in a call nothing");

    shell.appearance.choose("dark");
    CHECK(until([&] { return !left.dial.face().day && !right.dial.face().day; }, 500));  // at the change, not at the next second
    CHECK(!left.dial.face().asleep);
    shell.window->hide();
    CHECK(until([&] { return left.dial.face().asleep && right.dial.face().asleep; }, 4000));
    shell.window->show();
    CHECK(until([&] { return !left.dial.face().asleep && !right.dial.face().asleep; }, 900));
    std::puts("PASS DIAL-23 the dials are by night with the screen, asleep when it shows nothing, and awake with it");

    a.reset();  // one is taken away: the other works, and nothing is asked
    CHECK(until([&] { return !shell.dialScreens.there().right && shell.dialScreens.there().left; }) && !notice->isVisible());
    a = std::make_unique<PtyDial>(second, (home + "/ports/ttyACM0").toStdString(), 3);  // and one with the other's name comes
    CHECK(until([&] { return says("The dials have the same name. Neither works."); }) && !lit("dials.left"));
    CHECK(until([&] { return shell.dialScreens.ask() == "one-name" && !shell.dialScreens.there().left; }));
    QTest::mouseClick(shell.window, Qt::LeftButton, {}, notice->mapToScene({notice->width() / 2, notice->height() / 2}).toPoint());
    CHECK(!notice->isVisible());
    CHECK(host.markedAt().width() == 0);  // a touch, as any other: the mark of the right dial goes (DIAL-02)
    pass(1500);
    CHECK(!notice->isVisible());  // tapped away, until there is something else to say
    a.reset(), b.reset();
    a = std::make_unique<PtyDial>("dial-0200000000cc", (home + "/ports/ttyACM0").toStdString(), 3);
    CHECK(until([&] { return says("One dial is not known. Connect both."); }));
    end(usb);
    CHECK(until([&] { return !notice->isVisible(); }, 4000));
    std::puts("PASS DIAL-24 two with one name, and one that is not known: it is said; a tap puts it away; with the reader gone nothing is said");

    a.reset();
    a = std::make_unique<PtyDial>(first, (home + "/ports/ttyACM0").toStdString(), 3);
    b = std::make_unique<PtyDial>(second, (home + "/ports/ttyACM1").toStdString(), 3);
    const int fresh = asked;
    usb = run();  // it starts anew and knows both: no question, and the dials show what they are for within about a second
    CHECK(until([&] { return shows(*b, "Volume", (QByteArray::number(gain()) + " %").constData()) && shows(*a, "Cards", ""); }));
    a->moved(Kind::Forward, now());
    CHECK(until([&] { return host.markedAt().width() > 0 && !a->dial.face().words.empty(); }));  // and its moves come through
    CHECK(asked - fresh <= 2 && !notice->isVisible());
    end(usb);
    std::puts("PASS DIAL-25 the reader starts anew: no question, and the dials show what they did");
    return 0;
}
