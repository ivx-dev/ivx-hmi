// The car's two dials by their stand-in keys (system-ui/Dials.h, IVX-HMI 20.8): real key events to the System UI's window.
#include "Shell.h"

#include <QGuiApplication>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

#define CHECK(condition) do { if (!(condition)) { qCritical() << "Failed at" << __LINE__ << #condition; return 1; } } while (false)

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 13);
    qputenv("IVX_DIALS", "keys");
    ivx::ui::Shell shell;
    auto& host = shell.host;
    QList<ivx::experience::Decision> made;
    QObject::connect(&host, &ivx::ui::PresentationHost::decided, [&](const auto& d) { made << d; });
    CHECK(shell.load() && QTest::qWaitForWindowExposed(shell.window));
    const auto wait = [](auto condition) { return QTest::qWaitFor(condition, 4000); };
    const auto key = [&](Qt::Key k) { QTest::keyClick(shell.window, k); };
    const auto LeftBack = Qt::Key_F1, Left = Qt::Key_F2, LeftForward = Qt::Key_F3, RightBack = Qt::Key_F5, Right = Qt::Key_F6, RightForward = Qt::Key_F7;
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
    QTest::keyClick(shell.window, RightForward, Qt::ControlModifier);
    key(Qt::Key_F4);
    key(Qt::Key_Right);
    QKeyEvent held(QEvent::KeyPress, Right, Qt::NoModifier, {}, true);  // the key is held down: one press
    QCoreApplication::sendEvent(shell.window, &held);
    QTest::qWait(100);
    CHECK(made.size() == turned && host.active() == "one.full");
    shell.experience->call(true);
    for (const auto k : {Left, Right, RightBack, RightForward}) key(k);
    QTest::qWait(100);
    CHECK(made.size() == turned && host.active() == "one.full");
    key(LeftBack);
    CHECK(wait([&] { return gain() == before; }));
    shell.experience->call(false);
    std::puts("PASS DIAL-05 no other key is taken, a held one presses once; in a call only the volume is there");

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
    return 0;
}
