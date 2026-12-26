// The left pane under its rules in the System UI (IVX-HMI 20.11a): what a person does there, and what the car and a call do.
// The rules' two times are a second here, not ten.
#include "Shell.h"
#include "Support.h"
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <cstdio>
#include <optional>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

using Size = ivx::ui::PaneSize;
using Car = ivx::CarState;

// IVI Core's node without Theia: what State Management says of the car is the test's.
struct Said : ivx::PluginNodes {
    QString problem(const ivx::PluginManifest&) const override { return "no nodes here"; }
    void know(const ivx::PluginManifest&) override {}
    bool serve(QString*) override { return true; }
    std::unique_ptr<View> load(const ivx::PluginManifest&, ivx::ViewLink*, QString*) override { return nullptr; }
    void restart(uint32_t) override {}
    void screen(const ivx::Screen& now) override { stands = now; }
    ivx::Screen stands;  // as Nina is told
};

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 7);
    qputenv("IVX_POINTER", "1");  // a bench: the windows have arrows
    const auto root = qEnvironmentVariable("TEST_TMPDIR") + "/plugins", run = qEnvironmentVariable("RUN");
    const auto out = qEnvironmentVariable("OUT");
    auto wait = [](auto condition, int ms = 4000) { return QTest::qWaitFor(condition, ms); };
    auto text = manifest("test-radio", "TestRadio.View").replace("order: 20", "order: 40");
    text.replace("{id: card, kind: card}", "{id: card, kind: card}, {id: pane, kind: pane, folded: stays, parked: true}");
    CHECK(install(root, "test-radio", argv[2], text));
    Host host(argv[1], run + "/test-radio/ui.sock");
    CHECK(host.start(state("a", 1, "stopped")));

    {   // Rules that are not there: the shell is as without them.
        ivx::ui::Shell none;
        CHECK(!none.usePane("/nowhere/experience.rules"));
        std::puts("PASS UI-PR-01 no rules: no pane, and the shell stands");
    }
    ivx::ui::Shell shell;
    auto nodes = std::make_unique<Said>();
    auto* vehicle = nodes.get();
    shell.core.useNodes(std::move(nodes));
    CHECK(shell.discover(argv[3], argv[4], QString(argv[5]) + "/manifest.json"));
    CHECK(shell.core.discoverPlugins({root}, run, [] { return ivx::Platform{{"ivx-view/1"}, {}, {}}; })[0].outcome == ivx::PluginRead::Loaded);
    CHECK(shell.usePane(argv[6], 1));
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
    const auto swipe = [&](int by) {
        const QPoint a(200, 150), b(200, 250), way(by * 120, 0);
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
    CHECK(wait([&] { return shell.layout.pane() == Size::Over; }, 2000) && shell.host.active() == "radio.full");  // under it, still open
    shell.host.close({}, "persona");
    CHECK(wait([&] { return shell.host.mode() == "home"; }) && stays(Size::Over, 300));
    shell.host.settings();
    CHECK(is(Size::Container));
    shell.host.home();
    CHECK(wait([&] { return shell.layout.pane() == Size::Over; }, 2500));
    std::puts("PASS UI-PR-03 over the middle it makes room for a card and for the settings, and comes back when they are left alone");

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

    // The arrows of a bench with a mouse. They are where they were at every size, and lead back from each.
    {
        const auto press = [&](const char* name) {
            const auto p = at(name);
            if (p.x() < 0 || !QRect(0, 0, 1280, 400).contains(p)) return false;
            QTest::mouseClick(shell.window, Qt::LeftButton, {}, p);
            return true;
        };
        const auto able = [&](const char* name) { return shell.item(name)->property("able").toBool(); };
        const auto wide = [&](int width) { return wait([&] { return shell.item("pane")->isVisible() && shell.item("pane")->width() == width; }, 1500); };
        const auto nina = [&](bool there) { return wait([&] { return shell.host.projection().appliedPersona == there; }, 1500); };
        CHECK(is(Size::Container) && nina(true) && wide(455) && able("pane.smaller") && able("pane.larger"));
        const auto place = at("pane.smaller");
        CHECK(shell.item("pane.smaller")->width() >= 44 && QRect(0, 340, 60, 60).contains(place) && at("card.smaller").x() < 0);
        const auto clear = [&] {  // nothing of the occupant is under them
            const auto* of = shell.item("pane")->childItems().last();
            return of->mapToScene(QPointF(0, of->height())).y() <= shell.item("pane.arrows")->mapToScene(QPointF()).y();
        };
        CHECK(clear());
        shot("arrows-455");
        CHECK(press("pane.larger") && wide(910) && at("pane.smaller") == place && able("pane.larger"));
        CHECK(clear() && !shell.item("pane.home")->isVisible());  // the left arrow is the same step
        shot("arrows-910");
        CHECK(press("pane.larger") && nina(false) && wide(1280) && at("pane.smaller") == place && !able("pane.larger") && clear());
        shot("arrows-1280");
        CHECK(press("pane.larger") && stays(Size::Over, 200) && shell.item("pane")->width() == 1280);  // it is dim
        CHECK(press("pane.smaller") && nina(true) && wide(910));
        CHECK(press("pane.smaller") && wide(455));
        shell.host.minimize();  // small by her own button: no arrow brings her back
        CHECK(nina(false) && wide(640) && press("pane.larger") && wide(1280) && press("pane.smaller") && wide(640) && nina(false));
        CHECK(able("nina.larger") && !able("nina.smaller") && press("nina.larger") && nina(true) && wide(455));  // her own does
        CHECK(wait([&] { return at("nina.larger").x() < 0; }));  // and is gone: her window has its own
        shell.experience->call(true);
        CHECK(wait([&] { return !able("pane.larger"); }));
        shell.experience->call(false);
        CHECK(wait([&] { return able("pane.larger"); }));
        CHECK(press("pane.smaller") && is(Size::Folded) && wait([&] { return at("pane.smaller").x() < 0; }));
        // A card in the middle has Nina's room to take.
        shell.host.select("radio.full", "launcher");
        CHECK(wait([&] { return shell.host.active() == "radio.full" && at("card.larger").x() > 0; }));
        CHECK(!able("card.smaller") && able("card.larger") && press("card.larger") && nina(false));
        CHECK(shell.host.full()->mapToScene(QPointF(0, shell.host.full()->height())).y() <= shell.item("card.arrows")->mapToScene(QPointF()).y());
        shot("arrows-card-1280");
        CHECK(!able("card.larger") && press("card.smaller") && nina(true) && !able("card.smaller"));
        shell.host.home();
        CHECK(wait([&] { return shell.host.mode() == "home" && at("card.larger").x() < 0; }));
        CHECK(tap("launcher.test-radio") && is(Size::Container));
        std::puts("PASS UI-PR-08 the arrows: every size and back, dim where nothing is to be done, Nina back only if an arrow made her small");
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
    CHECK(word({Wish::Larger}, Outcome::Done) && shell.layout.pane() == Size::Over && word({Wish::Larger}, Outcome::AtItsLargest));
    CHECK(place(vehicle->stands, "test-radio") == Place::LeftLarge && !vehicle->stands.home);
    CHECK(word({Wish::Show, " RADIO "}, Outcome::Done) && shell.host.active() == "radio.full" && shell.layout.pane() == Size::Container);
    CHECK(place(after, "radio") == Place::Middle && place(after, "test-radio") == Place::Left);
    CHECK(word({Wish::Show, "Settings"}, Outcome::Done) && shell.host.mode() == "settings");
    CHECK(word({Wish::Show, "home"}, Outcome::Done) && shell.host.mode() == "home" && after.home);
    CHECK(word({Wish::Fold}, Outcome::Done) && shell.layout.pane() == Size::Folded && place(after, "test-radio") == Place::LeftFolded);
    CHECK(word({Wish::Show, "map"}, Outcome::NoSuchApp) && word({Wish::Show, "the map"}, Outcome::NoSuchApp) && word({Wish::Show, "the"}, Outcome::NoSuchApp));
    CHECK(word({Wish::Show, "The Radio"}, Outcome::Done) && shell.host.active() == "radio.full" && word({Wish::Show, "the home"}, Outcome::Done) && after.home);
    CHECK(word({Wish::Show, "the test radio"}, Outcome::Done) && place(after, "test-radio") == Place::Left && word({Wish::Fold}, Outcome::Done));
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
    return 0;
}
