// The left pane under its rules in the System UI (IVX-HMI 20.11a to 20.11d): what a person does there, and what the car and a call do.
// The rules' two times are a second here, not ten.
#include "Shell.h"
#include "Nodes.h"
#include "Support.h"
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <cstdio>
#include <optional>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

using Size = ivx::ui::PaneSize;
using Car = ivx::CarState;

// IVI Core's node without Theia (Nodes.h): what the plugins and State Management say is the test's.
struct Said : Nodes {
    void screen(const ivx::Screen& now) override { stands = now; }
    ivx::Screen stands;  // as Nina is told
};

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 10);
    qputenv("IVX_POINTER", "1");  // a bench with a mouse: Ctrl and a drag are its swipe
    const auto root = qEnvironmentVariable("TEST_TMPDIR") + "/plugins", run = qEnvironmentVariable("RUN");
    const auto out = qEnvironmentVariable("OUT");
    auto wait = [](auto condition, int ms = 4000) { return QTest::qWaitFor(condition, ms); };
    auto text = manifest("test-radio", "TestRadio.View").replace("order: 20", "order: 40");
    text.replace("{id: card, kind: card}", "{id: card, kind: card}, {id: pane, kind: pane, folded: stays, parked: true, priority: 2}");
    CHECK(install(root, "test-radio", argv[1], text));
    // Beside this film: a radio of the left pane, whose full view goes to the edge, a navigation, and one without a priority.
    const auto beside = [&](const QByteArray& name, const QByteArray& module, const char* library, const QByteArray& folded) {
        auto more = manifest(name, module).replace("order: 20", "order: 50").replace("Test radio", name.mid(5));
        more.replace("{id: full, kind: full}, {id: card, kind: card}", "{id: full, kind: full, head: false, edge: true}, {id: card, kind: card}, {id: pane, kind: pane, folded: " + folded + "}");
        return install(root, name, library, more);
    };
    CHECK(beside("test-music", "TestMusic.View", argv[6], "stays, on_full: fold, priority: 2") && beside("test-navigation", "TestNavigation.View", argv[7], "returns, priority: 1") &&
          beside("test-plain", "TestPlain.View", argv[8], "returns"));  // it says no priority

    // It opens with all that is free, and has the left window by a swipe (reach: full); with a menu, as Cabin.
    CHECK(install(root, "test-wide", argv[9], manifest("test-wide", "TestWide.View").replace("order: 20", "order: 60").replace("Test radio", "Wide")
        .replace("  presentations:", "  menu:\n    card: false\n    items:\n      - {id: seats, name: Seats, icon: seats, items: [{id: driver, name: Driver}]}\n      - {id: doors, name: Doors, icon: doors}\n  presentations:")
        .replace("{id: full, kind: full}, {id: card, kind: card}", "{id: full, kind: full, head: false, edge: true}, {id: card, kind: card}, {id: pane, kind: pane, folded: stays, reach: full, head: false, edge: true}")));

    {   // Rules that are not there: the shell is as without them.
        ivx::ui::Shell none;
        CHECK(!none.usePane("/nowhere/experience.rules"));
        std::puts("PASS UI-PR-01 no rules: no pane, and the shell stands");
    }
    ivx::ui::Shell shell;
    auto nodes = std::make_unique<Said>();
    auto* vehicle = nodes.get();
    shell.core.useNodes(std::move(nodes));
    CHECK(shell.discover(argv[2], argv[3], QString(argv[4]) + "/manifest.json"));
    for (const auto& read : shell.core.discoverPlugins({root}, [] { return ivx::Platform{{"ivx-view/1"}, {}, {}}; })) { if (read.outcome != ivx::PluginRead::Loaded) qCritical() << read.reason; CHECK(read.outcome == ivx::PluginRead::Loaded); }
    vehicle->start("test-radio", "a", 1, "stopped");
    CHECK(shell.usePane(argv[5], 1));
    CHECK(shell.load() && QTest::qWaitForWindowExposed(shell.window));
    std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice());
    const auto at = [&](const char* name) {
        auto* item = shell.item(name);
        return item && item->isVisible() ? item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint() : QPoint(-1, -1);
    };
    const auto tap = [&](const char* name) {
        const auto p = at(name);
        if (p.x() < 0) return false;
        QTest::touchEvent(shell.window, screen.get()).press(0, p);
        QTest::touchEvent(shell.window, screen.get()).release(0, p);
        return true;
    };
    const auto swipe = [&](int by, int x = 200) {
        const QPoint a(x, 150), b(x, 250), way(by * 120, 0);
        for (int i = 0; i <= 4; ++i) {
            auto touch = QTest::touchEvent(shell.window, screen.get());
            i ? touch.move(0, a + way * i / 4).move(1, b + way * i / 4) : touch.press(0, a).press(1, b);
        }
        QTest::touchEvent(shell.window, screen.get()).release(0, a + way).release(1, b + way);
    };
    const auto sign = [&](const char* name) { return QMetaObject::invokeMethod(shell.item("pane")->childItems().last(), name); };  // of its frame
    const auto is = [&](Size size) { return wait([&] { return shell.layout.pane() == size; }, 600); };
    const auto stays = [&](Size size, int ms) { QTest::qWait(ms); return shell.layout.pane() == size; };
    const auto parked = [&](Car car) { vehicle->car(car); };
    auto shot = [&](const char* name) {
        QTest::qWait(50);
        if (!out.isEmpty()) shell.window->grabWindow().save(out + "/" + name + ".png");
    };
    CHECK(wait([&] { return shell.host.card("test-radio") && shell.host.card("radio"); }));
    CHECK(wait([&] { return shell.inject("radio", 1, 100900000); }));
    parked(Car::Parked);
    CHECK(wait([&] { return shell.host.textAllowed(); }));

    // A card that draws itself opens its plugin as one in a frame does.
    CHECK(shell.host.card("test-radio")->property("expandable").toBool() && QMetaObject::invokeMethod(shell.host.card("test-radio"), "expand") && is(Size::Container) && shell.host.pane() == "test-radio");
    emit shell.host.paneClosed();
    CHECK(is(Size::Folded) && wait([&] { return shell.host.pane().isEmpty() && shell.host.card("test-radio"); }));
    CHECK(shell.host.pane().isEmpty() && tap("launcher.test-radio") && is(Size::Container));
    CHECK(shell.host.pane() == "test-radio" && shell.host.mode() == "home" && shell.host.stack().isEmpty());
    shot("rules-container");
    swipe(1);
    CHECK(is(Size::Over));
    swipe(-1);
    CHECK(is(Size::Container));
    CHECK(sign("fold") && is(Size::Folded) && stays(Size::Folded, 1500));
    CHECK(tap("launcher.test-radio") && is(Size::Container));
    std::puts("PASS UI-PR-02 its tab opens it beside the middle; two fingers, the fold sign and the tab move it by one size");

    swipe(1);
    CHECK(is(Size::Over) && stays(Size::Over, 1200));
    shell.host.select("radio.full", "persona");  // a card in answer to the person
    CHECK(is(Size::Container) && wait([&] { return shell.host.active() == "radio.full"; }));
    shot("rules-card");
    for (int i = 0; i < 4; ++i) {  // it is used: the pane waits
        QTest::qWait(500);
        QTest::touchEvent(shell.window, screen.get()).press(0, {680, 380});
        QTest::touchEvent(shell.window, screen.get()).release(0, {680, 380});
        CHECK(shell.layout.pane() == Size::Container);
    }
    CHECK(wait([&] { return shell.layout.pane() == Size::Over; }, 2500) && shell.host.active() == "radio.full");  // not touched: it stays open underneath
    // Asked for again while it is under there: it is seen, and not only said to be open. By a word, and by Nina's own tool.
    shell.host.select("radio.full", "persona");
    CHECK(is(Size::Container) && shell.host.active() == "radio.full" && wait([&] { return shell.layout.pane() == Size::Over; }, 2500));
    shell.experience->claim({"asked", 1, shell.host.projection().epoch, "radio", "tool", "asked", false});
    CHECK(is(Size::Container) && shell.host.active() == "radio.full" && wait([&] { return shell.layout.pane() == Size::Over; }, 2500));
    shell.host.close({}, "persona");
    CHECK(wait([&] { return shell.host.mode() == "home" && shell.layout.pane() == Size::Over; }));
    shell.host.settings();
    CHECK(is(Size::Container));
    shell.host.home();
    CHECK(wait([&] { return shell.layout.pane() == Size::Over; }, 2500));
    std::puts("PASS UI-PR-03 over the middle it makes room for a card and for the settings, and comes back when they are gone");

    shell.experience->call(true);
    CHECK(is(Size::Container) && stays(Size::Container, 1500));
    shell.experience->call(false);
    CHECK(is(Size::Over));
    const QPoint finger(200, 200);
    QTest::touchEvent(shell.window, screen.get()).press(0, finger);
    parked(Car::Driving);
    CHECK(is(Size::Folded));  // under the finger too
    QTest::touchEvent(shell.window, screen.get()).release(0, finger);
    CHECK(tap("launcher.test-radio") && stays(Size::Folded, 300) && shell.host.pane() == "test-radio");
    parked(Car::Parked);
    CHECK(wait([&] { return shell.layout.pane() == Size::Over; }, 2000));
    std::puts("PASS UI-PR-04 a call holds it beside the middle; a picture for a parked car is away at once when it moves, and back");

    swipe(-1);
    CHECK(is(Size::Container) && sign("close") && is(Size::Folded) && shell.host.pane().isEmpty());
    CHECK(tap("launcher.test-radio") && is(Size::Container) && shell.core.setEnabled("test-radio", false) && wait([&] { return shell.host.pane().isEmpty(); }));
    CHECK(shell.core.setEnabled("test-radio", true));
    CHECK(wait([&] { return shell.host.card("test-radio") != nullptr; }) && tap("launcher.test-radio") && is(Size::Container));
    std::puts("PASS UI-PR-05 the cross ends it, and so does its plugin turned off; its tab opens it anew");


    // Two fingers move a border the way they go, on every window alike, and the opposite leads back (IVX-HMI 20.11b).
    {
        const auto stands = [&](int left, int middle, bool nina) {
            const bool so = wait([&] {
                const auto* p = shell.item("pane");
                return (p->isVisible() ? int(p->width()) : 0) == left && shell.host.projection().appliedPersona == nina && (left > 640 || shell.layout.application().width() == middle);
            }, 1500);
            if (!so) qCritical() << "not" << left << middle << nina << "but" << shell.item("pane")->isVisible() << shell.item("pane")->width() << shell.layout.application() << shell.host.projection().appliedPersona;
            return so;
        };
        CHECK(stands(480, 480, true));
        swipe(1, 600);  // the middle: Nina is small, and open again
        CHECK(stands(640, 640, false));
        swipe(1, 800);
        CHECK(stays(Size::Container, 200) && stands(640, 640, false));
        swipe(-1, 1000);
        CHECK(stands(480, 480, true));
        swipe(-1, 700);  // she is open: no other border moves
        CHECK(stays(Size::Container, 200) && stands(480, 480, true));
        swipe(1);  // the left one: over the middle, then over Nina too, and back
        CHECK(stands(960, 0, true));
        swipe(1);
        CHECK(stands(1280, 0, false));
        swipe(1);
        CHECK(stands(1280, 0, false));
        shell.host.select("radio.full", "persona");  // a card needs room: what was pushed small comes back meanwhile
        CHECK(stands(480, 480, true));
        shell.host.close({}, "persona");
        CHECK(wait([&] { return shell.layout.pane() == Size::Over; }, 2500) && stands(1280, 0, false));
        swipe(-1);
        CHECK(stands(960, 0, true));
        swipe(-1);
        CHECK(stands(480, 480, true));
        shell.host.minimize();  // small by the person: she stays so, whatever the left one does
        CHECK(stands(640, 640, false));
        swipe(1);
        CHECK(stands(1280, 0, false));
        swipe(-1);
        CHECK(stands(640, 640, false));
        CHECK(at("orb").x() > 0);
        swipe(-1, at("orb").x());  // and by her sign she is open
        CHECK(stands(480, 480, true));
        // Her sign is small: one finger is on it and the other beside it, or both beside it. It is hers all the same.
        const auto from_sign = [&](const char* sign, QPoint second) {
            const QPoint a = at(sign), b = a + second, way(-120, 0);
            for (int i = 0; i <= 4; ++i) {
                auto touch = QTest::touchEvent(shell.window, screen.get());
                i ? touch.move(0, a + way * i / 4).move(1, b + way * i / 4) : touch.press(0, a).press(1, b);
            }
            QTest::touchEvent(shell.window, screen.get()).release(0, a + way).release(1, b + way);
        };
        for (const QPoint second : {QPoint(0, 60), QPoint(-50, 20), QPoint(0, 20)}) {
            shell.host.minimize();
            CHECK(stands(640, 640, false));
            from_sign("orb", second);
            CHECK(stands(480, 480, true));
            swipe(1);
            CHECK(stands(960, 0, true));
            shell.host.minimize();
            CHECK(stands(1280, 0, false));
            from_sign("pane.nina", second);
            CHECK(stands(960, 0, true));
            swipe(-1);
            CHECK(stands(480, 480, true));
        }
        const QPoint from(300, 200), to(450, 205);  // Ctrl and a drag of the mouse: the same step
        QTest::mousePress(shell.window, Qt::LeftButton, Qt::ControlModifier, from);
        QTest::mouseRelease(shell.window, Qt::LeftButton, Qt::ControlModifier, to);
        CHECK(stands(960, 0, true));
        QTest::mousePress(shell.window, Qt::LeftButton, Qt::ControlModifier, to);
        QTest::mouseRelease(shell.window, Qt::LeftButton, Qt::ControlModifier, from);
        CHECK(stands(480, 480, true));
        // Every source, the same result for the same step.
        const std::vector<std::pair<const char*, std::function<void(int)>>> sources{
            {"fingers", [&](int by) { swipe(by); }},
            {"a message", [&](int by) { shell.host.step("left", by > 0 ? "right" : "left"); }}};
        for (const auto& [name, step] : sources) {
            step(1);
            CHECK(stands(960, 0, true));
            step(1);
            CHECK(stands(1280, 0, false));
            step(-1);
            CHECK(stands(960, 0, true));
            step(-1);
            CHECK(stands(480, 480, true));
            step(-1);
            CHECK(stands(0, 960, true) && tap("launcher.test-radio") && stands(480, 480, true));
        }
        CHECK(!shell.host.step("left", "up") && !shell.host.step("home", "left"));
        std::puts("PASS UI-PR-09 a swipe moves its border on every window and its opposite leads back; pushed small she comes back, small by the person not; fingers, mouse and a message alike");
    }

    // The tips (IVX-HMI 20.11c): where a view opens, by what stands on the screen, with Nina open and small.
    {
        const auto left = [&] { return shell.layout.paneShown() ? shell.host.pane() : QString(); };
        const auto middle = [&] { return shell.host.mode() == "full" ? shell.host.active().section('.', 0, 0) : shell.host.mode(); };
        const auto stands = [&](const char* l, const char* m, bool nina) {
            const int all = nina ? 960 : 1280, beside = *l ? all / 2 : all;
            const bool so = wait([&] {
                const auto* full = shell.host.full();
                return left() == l && middle() == m && shell.layout.pane() != Size::Over && shell.host.projection().appliedPersona == nina && shell.layout.application().width() == beside &&
                       (middle() == "home" || (full && full->isVisible() && full->width() > beside - 21));
            }, 1500);
            if (!so) qCritical() << "not" << l << m << nina << "but" << left() << middle() << shell.layout.application();
            return so;
        };
        const auto open = [&](const char* who) { shell.host.select(QString(who) + ".full", "launcher"); };
        const auto clear = [&] {
            for (int i = 0; i < 6 && (shell.host.mode() != "home" || !shell.host.stack().isEmpty() || !shell.host.pane().isEmpty()); ++i) {
                if (!shell.host.pane().isEmpty()) emit shell.host.paneClosed();
                for (const auto& card : shell.host.stack()) shell.host.close(card.toMap()["presentation"].toString(), "persona");
                QTest::qWait(60);
            }
            return shell.host.mode() == "home" && shell.host.pane().isEmpty();
        };
        QJsonObject said;
        int lines = 0;
        const auto hears = QObject::connect(&shell.host, &ivx::ui::PresentationHost::reported, shell.window, [&](const QString& line) {
            said = QJsonDocument::fromJson(line.toUtf8()).object();
            ++lines;
        });
        for (const bool nina : {true, false}) {
            CHECK(clear());
            nina ? shell.host.restore() : shell.host.minimize();
            // `full`: the left is free; a film stays; navigation stays; the radio makes room, and is back.
            open("radio");
            CHECK(stands("", "radio", nina) && clear());
            for (const char* who : {"test-radio", "test-navigation"}) {
                open(who);
                CHECK(stands(who, "home", nina));
                open("radio");
                CHECK(stands(who, "radio", nina) && stays(Size::Container, 1500) && clear());
            }
            open("test-music");
            CHECK(stands("test-music", "home", nina));
            open("radio");
            CHECK(stands("", "radio", nina) && shell.host.pane() == "test-music" && stays(Size::Folded, 1500) && shell.host.card("test-music"));
            shell.host.close({}, "card");
            CHECK(stands("test-music", "home", nina) && wait([&] { return !shell.host.card("test-music"); }));  // it is no card of Home and the left window at once
            open("radio");
            CHECK(stands("", "radio", nina));
            open("test-music");  // called back, beside the view
            CHECK(stands("test-music", "radio", nina) && clear());
            // `left`: a film and a radio beside navigation are in the middle; navigation has the left before either.
            for (const char* who : {"test-radio", "test-music"}) {
                open("test-navigation");
                CHECK(stands("test-navigation", "home", nina));
                open(who);
                CHECK(stands("test-navigation", who, nina) && clear());
                open(who);
                CHECK(stands(who, "home", nina));
                open("radio");  // a card in the middle: it is a glyph then
                CHECK(wait([&] { return middle() == "radio"; }));
                if (left() != who) open(who);
                open("test-navigation");
                CHECK(stands("test-navigation", who, nina) && shell.host.stack().size() == 2);
                CHECK(shell.host.sizes()["left"].toMap()["right"].toBool() && !shell.host.sizes()["left"].toMap()["left"].toBool() && clear());  // a step larger can be made, smaller not
            }
            open("test-music");
            CHECK(stands("test-music", "home", nina));
            open("test-radio");
            CHECK(stands("test-music", "test-radio", nina) && clear());
            // What stands over the middle is one step smaller for what is opened, and has it again.
            open("test-navigation");
            CHECK(stands("test-navigation", "home", nina));
            emit shell.host.paneStep(1);
            CHECK(is(Size::Over));
            open("test-radio");
            CHECK(stands("test-navigation", "test-radio", nina));
            shell.host.close({}, "card");
            CHECK(wait([&] { return shell.layout.pane() == Size::Over; }, 2500) && clear());
            // Its room changes: it is the same view.
            open("radio");
            CHECK(stands("", "radio", nina));
            const QPointer<QQuickItem> view = shell.host.full();
            open("test-navigation");
            CHECK(stands("test-navigation", "radio", nina) && view && shell.host.full() == view);
            // From edge to edge where the manifest says so, with the margins of a card where it does not.
            open("test-music");
            CHECK(stands("test-navigation", "test-music", nina));
            const auto* full = shell.host.full();
            const auto at = full->mapRectToScene(full->boundingRect());
            CHECK(at.x() == shell.layout.paneRoom() && at.width() == shell.layout.application().width() && at.y() == 62);
            shot(nina ? "tips-open" : "tips-small");
            CHECK(clear());
        }
        // 20.11d, every pair: an opening never takes the left from one of the same priority or a higher one.
        const std::pair<const char*, int> all[] = {{"test-navigation", 1}, {"test-radio", 2}, {"test-music", 2}, {"test-plain", 3}};
        for (const bool nina : {true, false}) for (const bool wide : {false, true}) for (const auto& [there, first] : all) for (const auto& [next, second] : all) {
            if (there == next) continue;
            CHECK(clear());
            nina ? shell.host.restore() : shell.host.minimize();
            open(there);
            CHECK(stands(there, "home", nina));
            if (wide) emit shell.host.paneStep(1);
            CHECK(is(wide ? Size::Over : Size::Container));
            open(next);
            const bool takes = second < first;
            if (!stands(takes ? next : there, takes ? there : next, nina)) qCritical() << there << "wide" << wide << "and then" << next;
            CHECK(stands(takes ? next : there, takes ? there : next, nina) && shell.layout.pane() == Size::Container);
            CHECK(shell.host.stack().size() == 1 && !said.contains("folded"));  // each is there once, and nothing is folded or closed
        }
        CHECK(clear());
        // 20.11e: one that waited has the left when it is free, and what gave it up has it again; the same view, no new one.
        shell.host.restore();
        open("test-music");
        CHECK(stands("test-music", "home", true));
        open("test-navigation");
        CHECK(stands("test-navigation", "test-music", true));
        emit shell.host.paneClosed();  // the route is driven
        CHECK(stands("test-music", "home", true) && shell.host.stack().isEmpty());
        open("test-radio");
        CHECK(stands("test-music", "test-radio", true));
        shell.host.home();
        CHECK(stands("test-music", "home", true));
        emit shell.host.paneHidden();  // put away by the person: a film that waited has it
        CHECK(stands("test-radio", "home", true));
        open("test-music");
        CHECK(stands("test-radio", "test-music", true));
        shell.host.close({}, "card");  // closed while it waits: it comes no more
        CHECK(stands("test-radio", "home", true));
        emit shell.host.paneClosed();
        CHECK(stands("", "home", true) && stays(Size::Folded, 1500));
        // The car drives: the radio has the left meanwhile, and the film again when the car stands.
        open("test-radio");
        CHECK(stands("test-radio", "home", true));
        open("test-music");
        CHECK(stands("test-radio", "test-music", true));
        parked(Car::Driving);
        CHECK(stands("test-music", "home", true));
        parked(Car::Parked);
        CHECK(wait([&] { return left() == "test-radio" && shell.layout.pane() == Size::Container; }) && clear());
        // A film in the middle: when the car drives it is its card on Home, also under a finger once that is lifted, and up when the car stands.
        open("test-navigation");
        CHECK(stands("test-navigation", "home", true));
        open("test-radio");
        CHECK(stands("test-navigation", "test-radio", true));
        parked(Car::Driving);
        CHECK(stands("test-navigation", "home", true) && shell.host.card("test-radio") && shell.host.card("test-radio")->isVisible());
        QTest::qWait(1500);
        CHECK(middle() == "home" && left() == "test-navigation");
        parked(Car::Parked);
        CHECK(stands("test-navigation", "test-radio", true));
        parked(Car::Driving);
        CHECK(stands("test-navigation", "home", true));
        open("radio");  // they turned to something else: it stays where it is
        CHECK(stands("test-navigation", "radio", true));
        parked(Car::Parked);
        QTest::qWait(400);
        CHECK(stands("test-navigation", "radio", true) && clear());
        // A turn cannot wait: navigation folded by its corner button is there at once.
        open("test-navigation");
        CHECK(stands("test-navigation", "home", true) && sign("fold") && is(Size::Folded));
        emit shell.host.paneUrgent("test-music");
        CHECK(stays(Size::Folded, 200));
        emit shell.host.paneUrgent("test-navigation");
        CHECK(wait([&] { return shell.layout.pane() == Size::Container; }, 300) && clear());
        // Navigation made smaller by a swipe stays so; its fold button is "not now". A view made it smaller: it grows again.
        open("test-navigation");
        CHECK(stands("test-navigation", "home", true));
        swipe(1);
        CHECK(is(Size::Over));
        swipe(-1);
        CHECK(is(Size::Container) && stays(Size::Container, 2500));
        swipe(-1);
        CHECK(stays(Size::Container, 300));
        CHECK(sign("fold") && is(Size::Folded) && wait([&] { return shell.layout.pane() == Size::Container; }, 2500));
        // A swipe to the right on Home, or on an opened view, makes Nina small and nothing else.
        swipe(1, 600);
        CHECK(stands("test-navigation", "home", false));
        swipe(-1, 1000);
        CHECK(stands("test-navigation", "home", true));
        open("radio");
        CHECK(stands("test-navigation", "radio", true));
        swipe(1, 600);
        CHECK(stands("test-navigation", "radio", false));
        swipe(-1, 1000);
        CHECK(stands("test-navigation", "radio", true) && clear());
        std::puts("PASS UI-PR-14 one that waited has the left when it is free and one that gave it up has it again; navigation made smaller stays so; a swipe on the middle makes Nina small");
        std::puts("PASS UI-PR-13 the priorities: every pair, with Nina open and small, beside the middle and over it; who has the same or a higher one stays on the left, the other is in the middle");
        shell.host.restore();
        CHECK(stands("", "home", true));
        // Nothing opens or moves under a finger that is down.
        open("test-music");
        CHECK(stands("test-music", "home", true));
        QTest::touchEvent(shell.window, screen.get()).press(0, {200, 200});
        open("radio");
        QTest::qWait(400);
        CHECK(left() == "test-music" && middle() == "home");
        QTest::touchEvent(shell.window, screen.get()).release(0, {200, 200});
        CHECK(stands("", "radio", true));
        // Who tests the car reads it: how long until the way back, and what is folded away.
        CHECK(wait([&] { return said["folded"].toObject()["app"] == "test-music"; }) && said["folded"].toObject()["active"].isNull() && said["back_s"] == 1 && said["left"].isNull());
        CHECK(said["middle"].toObject()["app"] == "radio" && clear());
        // A finger rests on what is opened, and a word opens navigation: no line of the layout before it is lifted, and then one.
        open("radio");
        CHECK(stands("", "radio", true));
        QTest::qWait(1500);
        QTest::touchEvent(shell.window, screen.get()).press(0, {700, 250});
        const int before = lines;
        open("test-navigation");
        QTest::qWait(1500);
        CHECK(lines == before && left().isEmpty() && middle() == "radio");
        QTest::touchEvent(shell.window, screen.get()).release(0, {700, 250});
        CHECK(stands("test-navigation", "radio", true) && wait([&] { return lines == before + 1; }) && said["left"].toObject()["app"] == "test-navigation" && !said.contains("folded") && clear());
        // One that opens with all that is free, and has the left window by two fingers on it.
        {
            const char* wide = "test-wide";
            const auto pane = [&] { return shell.item("pane")->childItems().last(); };
            const auto view = [&](const char* v) { return wait([&] { auto* m = pane()->property("model").value<QObject*>(); return shell.host.view(wide) == v && m && m->property("view") == v; }); };
            const auto menu = [&] { return shell.item("launcher.test-wide")->property("expanded").toBool(); };
            const auto may = [&](const char* w, const char* way) { return shell.host.sizes()[w].toMap()[way].toBool(); };
            shell.host.restore();
            open(wide);
            CHECK(stands("", wide, true) && may("middle", "left") && menu());
            swipe(-1, 600);
            CHECK(stands(wide, "home", true) && wait([&] { return shell.host.stack().isEmpty() && said["left"].toObject()["app"] == wide && !shell.host.card(wide); }));
            shot("reach-left");
            swipe(1);  // the opposite leads back, with the top bar and its menu
            CHECK(stands("", wide, true) && shell.host.pane().isEmpty());
            swipe(1, 600);
            CHECK(stands("", wide, false));
            swipe(-1, 600);
            CHECK(stands("", wide, true));
            const QPoint from(700, 200), to(560, 205);  // Ctrl and a drag of the mouse
            QTest::mousePress(shell.window, Qt::LeftButton, Qt::ControlModifier, from);
            QTest::mouseRelease(shell.window, Qt::LeftButton, Qt::ControlModifier, to);
            CHECK(stands(wide, "home", true));
            // Its page asks for a node of its menu, its button is pressed, and a deed of Nina's follows: at the left, and no second one.
            CHECK(wait(menu) && QMetaObject::invokeMethod(pane()->property("model").value<QObject*>(), "askView", Q_ARG(QString, "doors")) && view("doors"));
            QTest::qWait(500);  // its ellipse opens, and is brought into sight
            shot("reach-menu");
            CHECK(tap("launcher.test-wide.seats") && view("seats") && stands(wide, "home", true));
            std::optional<ivx::Screen::Outcome> came;
            const auto deed = [&](const char* node) {
                came.reset();
                ivx::Screen::Wish wish{ivx::Screen::Wish::Attend, wide};
                wish.view = node, wish.cause = "door_open";
                vehicle->asked(wish, [&](ivx::Screen::Outcome o, const ivx::Screen&) { came = o; });
                return wait([&] { return came.has_value(); }, 2500) && *came == ivx::Screen::Outcome::Done;
            };
            CHECK(deed("doors") && view("doors") && stands(wide, "home", true) && shell.host.stack().isEmpty());
            open("radio");  // beside another view: the menu is still there, for that one has none
            CHECK(stands(wide, "radio", true) && menu() && deed("") && view("doors"));
            swipe(1);  // whole again it is over that one, which stays open under it
            CHECK(stands("", wide, true) && shell.host.stack().size() == 2);
            swipe(-1, 600);
            // Folded away: its tab and a deed bring it back where it was, the page as it stood.
            CHECK(stands(wide, "home", true));
            swipe(-1);
            CHECK(stands("", "home", true) && shell.host.pane() == wide && !menu() && stays(Size::Folded, 1500));
            CHECK(deed("") && stands(wide, "home", true) && view("doors"));
            swipe(-1);
            CHECK(stands("", "home", true) && tap("launcher.test-wide.self") && stands(wide, "home", true));
            emit shell.host.paneClosed();
            CHECK(stands("", "home", true));
            open(wide);  // ended there, it opens anew with all that is free
            CHECK(stands("", wide, true) && clear());
            // Beside those that have a priority: it takes the left from none, and gives it to each.
            for (const char* who : {"test-navigation", "test-radio"}) {
                open(who);
                CHECK(stands(who, "home", true));
                open(wide);
                CHECK(stands(who, wide, true) && !may("middle", "left"));
                swipe(-1, 700);
                CHECK(stays(Size::Container, 300) && stands(who, wide, true) && clear());
            }
            open("test-music");
            CHECK(stands("test-music", "home", true));
            open(wide);
            CHECK(stands("", wide, true) && shell.host.pane() == "test-music");
            swipe(-1, 600);  // the radio had made room: it is there again beside it
            CHECK(stands("test-music", wide, true));
            swipe(-1);  // and put away it leaves the place to it
            CHECK(stands(wide, "home", true));
            open("test-navigation");
            CHECK(stands("test-navigation", wide, true) && clear());
            std::puts("PASS UI-PR-16 one that opens with all that is free goes to the left window by two fingers and back; its menu, its page's wish and a deed of Nina's find it there");
        }
        // A film while the car drives: nowhere, and not later by itself.
        parked(Car::Driving);
        CHECK(wait([&] { return !shell.host.textAllowed(); }));
        open("test-radio");
        QTest::qWait(300);
        CHECK(shell.host.pane().isEmpty() && middle() == "home");
        parked(Car::Parked);
        CHECK(wait([&] { return shell.host.textAllowed(); }) && stays(Size::Folded, 300) && shell.host.pane().isEmpty());
        CHECK(tap("launcher.test-radio") && is(Size::Container));
        QObject::disconnect(hears);
        std::puts("PASS UI-PR-10 the tips: every row with Nina open and small; nothing is closed for it, the radio makes room, navigation is on the left, and nothing moves under a finger");
    }

    // Nina's word (plugins/screen): what a finger does, and the answer says what came of it.
    using Wish = ivx::Screen::Wish;
    using Outcome = ivx::Screen::Outcome;
    using Place = ivx::Screen::Place;
    std::optional<Outcome> outcome;
    ivx::Screen after;
    const auto word = [&](Wish wish, Outcome want) {
        outcome.reset();
        vehicle->asked(wish, [&](Outcome o, const ivx::Screen& s) { outcome = o; after = s; });
        const bool so = wait([&] { return outcome.has_value(); }, 2500) && *outcome == want;
        if (!so) qCritical() << "the answer" << (outcome ? int(*outcome) : -1) << "not" << int(want);
        return so;
    };
    const auto place = [](const ivx::Screen& s, const char* id) {
        for (const auto& a : s.apps) if (a.id == id) return a.place;
        return Place::Nowhere;
    };
    CHECK(sign("close") && is(Size::Folded) && shell.host.pane().isEmpty());
    CHECK(word({Wish::Fold}, Outcome::NothingThere) && word({Wish::Larger}, Outcome::NothingThere));
    CHECK(word({Wish::Show, "test-radio"}, Outcome::Done) && shell.layout.pane() == Size::Container && place(after, "test-radio") == Place::Left);
    CHECK(word({Wish::Larger}, Outcome::Done) && shell.layout.pane() == Size::Over && word({Wish::Larger}, Outcome::Done) && shell.item("pane")->width() == 1280 && word({Wish::Larger}, Outcome::AtItsLargest));
    CHECK(word({Wish::Smaller}, Outcome::Done) && shell.item("pane")->width() == 960 && shell.layout.pane() == Size::Over);
    CHECK(place(vehicle->stands, "test-radio") == Place::LeftLarge && !vehicle->stands.home);
    CHECK(word({Wish::Show, " RADIO "}, Outcome::Done) && shell.host.active() == "radio.full" && shell.layout.pane() == Size::Container);
    CHECK(place(after, "radio") == Place::Middle && place(after, "test-radio") == Place::Left);
    CHECK(word({Wish::Show, "Settings"}, Outcome::Done) && shell.host.mode() == "settings");
    CHECK(word({Wish::Show, "home"}, Outcome::Done) && shell.host.mode() == "home" && after.home);
    CHECK(word({Wish::Fold}, Outcome::Done) && shell.layout.pane() == Size::Folded && place(after, "test-radio") == Place::LeftFolded);
    CHECK(word({Wish::Show, "map"}, Outcome::NoSuchApp) && word({Wish::Show, "the map"}, Outcome::NoSuchApp) && word({Wish::Show, "the"}, Outcome::NoSuchApp));
    CHECK(word({Wish::Show, "The Radio"}, Outcome::Done) && shell.host.active() == "radio.full" && word({Wish::Show, "the home"}, Outcome::Done) && after.home);
    CHECK(word({Wish::Show, "the test radio"}, Outcome::Done) && place(after, "test-radio") == Place::Left);  // beside Home, which they turned to just before
    CHECK(wait([&] { return place(vehicle->stands, "test-radio") == Place::LeftLarge; }, 2500) && word({Wish::Fold}, Outcome::Done));
    CHECK(word({Wish::Show, "test-music"}, Outcome::Done) && place(after, "test-music") == Place::Left && word({Wish::Show, "test-navigation"}, Outcome::Done));
    CHECK(wait([&] { return place(vehicle->stands, "test-navigation") == Place::Left && place(vehicle->stands, "test-music") == Place::Middle; }) && word({Wish::Show, "test-radio"}, Outcome::Done) && place(after, "test-navigation") == Place::Left && place(after, "test-radio") == Place::Middle);
    for (int i = 0; i < 6 && !shell.host.stack().isEmpty(); ++i) {
        for (const auto& card : shell.host.stack()) shell.host.close(card.toMap()["presentation"].toString(), "persona");
        QTest::qWait(60);
    }
    // What follows a deed of hers (Attend) with navigation at the left: it keeps the pane. Over the middle it makes room, and has its
    // width again after the rules' time (a second here), with the page under it.
    CHECK(word({Wish::Show, "test-navigation"}, Outcome::Done) && place(after, "test-navigation") == Place::Left && word({Wish::Show, "home"}, Outcome::Done));
    CHECK(word({Wish::Attend, "radio", {}, "a_deed"}, Outcome::Done) && place(after, "radio") == Place::Middle && place(after, "test-navigation") == Place::Left);
    CHECK(word({Wish::Show, "home"}, Outcome::Done) && word({Wish::Larger}, Outcome::Done) && shell.layout.pane() == Size::Over);
    CHECK(word({Wish::Attend, "radio", {}, "a_deed"}, Outcome::Done) && place(after, "radio") == Place::Middle && place(after, "test-navigation") == Place::Left);
    CHECK(wait([&] { return place(vehicle->stands, "test-navigation") == Place::LeftLarge; }, 2500) && shell.host.active() == "radio.full");
    CHECK(word({Wish::Attend, "radio", {}, "a_deed"}, Outcome::Done) && place(after, "radio") == Place::Middle);  // it is up, and was covered
    CHECK(word({Wish::Show, "home"}, Outcome::Done));
    for (const auto& card : shell.host.stack()) shell.host.close(card.toMap()["presentation"].toString(), "persona");
    CHECK(wait([&] { return shell.host.stack().isEmpty(); }));
    std::puts("PASS UI-PR-15 what follows a deed of hers comes up beside navigation, which keeps the left window and its width");
    CHECK(shell.host.stack().isEmpty() && sign("close") && is(Size::Folded) && word({Wish::Show, "test-radio"}, Outcome::Done) && word({Wish::Fold}, Outcome::Done));
    std::puts("PASS UI-PR-06 by a word: shown at the left or in the middle, larger, folded, Home; what is not there is said");
    parked(Car::Driving);
    CHECK(wait([&] { return !shell.host.textAllowed(); }));
    CHECK(word({Wish::Show, "test-radio"}, Outcome::OnlyParked) && word({Wish::Show, "radio"}, Outcome::Done));
    parked(Car::Parked);
    CHECK(stays(Size::Folded, 1500) && word({Wish::Show, "test-radio"}, Outcome::Done));
    // A call holds the size, and she is not told that it is done.
    shell.experience->call(true);
    QTest::qWait(200);
    CHECK(word({Wish::Larger}, Outcome::NotSeen) && shell.layout.pane() == Size::Container);
    shell.experience->call(false);
    std::puts("PASS UI-PR-07 by a word: no film while the car drives, nor later by itself; what did not come about is not said to be there");
    {   // What is covered entirely is not drawn (20.11a): counted by the pictures of the window. What moves on Home rests while it is not visible.
        CHECK(word({Wish::Show, "home"}, Outcome::Done));
        QQmlComponent moves(qmlEngine(shell.item("home.cards")));
        moves.setData("import QtQuick\nRectangle { width: 40; height: 40; NumberAnimation on rotation { from: 0; to: 360; duration: 700; loops: Animation.Infinite; running: visible } }", {});
        std::unique_ptr<QQuickItem> on_home(qobject_cast<QQuickItem*>(moves.create()));
        CHECK(on_home);
        on_home->setParentItem(shell.item("home.cards"));
        int pictures = 0;
        const auto counting = QObject::connect(shell.window, &QQuickWindow::frameSwapped, shell.window, [&] { ++pictures; });
        const auto drawn = [&] {
            QTest::qWait(500);  // it has come to rest
            pictures = 0;
            QTest::qWait(1000);
            return pictures;
        };
        CHECK(word({Wish::Show, "test-radio"}, Outcome::Done) && shell.layout.pane() == Size::Container);
        const int beside = drawn();
        CHECK(word({Wish::Larger}, Outcome::Done) && shell.layout.pane() == Size::Over);
        const int over = drawn();
        std::printf("Home beside the left window: %d pictures in a second, under it: %d\n", beside, over);
        CHECK(beside > 10 && over < 3 && !on_home->isVisible() && shell.host.mode() == "home");
        // A view under it too, and it is still what is up.
        CHECK(word({Wish::Show, "radio"}, Outcome::Done) && shell.layout.pane() == Size::Container);
        CHECK(wait([&] { return shell.layout.pane() == Size::Over; }, 2500) && shell.host.active() == "radio.full" && !shell.item("fullSlot")->childItems().last()->isVisible());
        shell.host.minimize();
        CHECK(wait([&] { return !shell.host.projection().appliedPersona; }) && shell.host.active() == "radio.full");
        shell.host.restore();
        CHECK(wait([&] { return shell.host.projection().appliedPersona; }) && word({Wish::Smaller}, Outcome::Done) && shell.item("fullSlot")->childItems().last()->isVisible());
        CHECK(word({Wish::Show, "home"}, Outcome::Done) && wait([&] { return on_home->isVisible() || shell.layout.paneOver(); }));
        QObject::disconnect(counting);
        std::puts("PASS UI-PR-12 what the left window covers is not drawn, and is there again as it was");
    }
    {   // Her size over a start: small by the person, not by the left window.
        const auto file = run + "/kept/system-ui.json";
        const auto begins = [&](const QString& with) {  // a shell that finds this: is Nina open in it?
            ivx::ui::Shell next;
            if (!next.load()) return -1;
            next.host.keep(with);
            QTest::qWait(300);
            return int(next.layout.personaExpanded() && next.host.projection().appliedPersona);
        };
        const auto nina = [&](bool there) { return wait([&] { return shell.host.projection().appliedPersona == there; }); };
        shell.host.restore();
        CHECK(nina(true) && begins(file) == 1);  // nothing is kept yet
        shell.host.keep(file);
        CHECK(word({Wish::Show, "test-radio"}, Outcome::Done) && word({Wish::Larger}, Outcome::Done) && shell.host.step("left", "right") && nina(false));
        CHECK(begins(file) == 1);  // the left window pushed her
        CHECK(shell.host.step("left", "left") && nina(true));
        shell.host.minimize();
        CHECK(nina(false) && begins(file) == 0 && begins(file) == 0);
        shell.host.restore();
        CHECK(nina(true) && begins(file) == 1);
        QFile broken(file);
        CHECK(broken.open(QIODevice::WriteOnly) && broken.write("{\"nina\":") > 0);
        broken.close();
        CHECK(begins(file) == 1);
    }
    std::puts("PASS UI-PR-11 small by the person she is small after a start, by the left window or with a file that cannot be read she is open");
    return 0;
}
