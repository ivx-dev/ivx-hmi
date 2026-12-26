// A plugin in the System UI (IVX-HMI §19): the launcher, its Home card and its
// full view through L8, beside the FM fixture, which must not notice.
#include "Shell.h"
#include "Support.h"
#include <QGuiApplication>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

using State = ivx::Registry::State;
using Size = ivx::ui::PaneSize;

// IVI Core's node without Theia: what the supervisor says is the test's.
struct Said : ivx::PluginNodes {
    std::vector<uint32_t> restarted;
    QString problem(const ivx::PluginManifest&) const override { return "no nodes here"; }
    void know(const ivx::PluginManifest&) override {}
    bool serve(QString*) override { return true; }
    std::unique_ptr<View> load(const ivx::PluginManifest&, ivx::ViewLink*, QString*) override { return nullptr; }
    void restart(uint32_t id) override { restarted.push_back(id); }
    void plugins(const std::vector<ivx::CarPlugin>& now) override { all = now; }
    std::vector<ivx::CarPlugin> all;
    ivx::CarPlugin of(const QString& name) const {
        for (const auto& one : all) if (one.name == name) return one;
        return {};
    }
};

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 6);
    const auto root = qEnvironmentVariable("TEST_TMPDIR") + "/plugins", run = qEnvironmentVariable("RUN");
    const auto out = qEnvironmentVariable("OUT");
    auto wait = [](auto condition, int ms = 4000) { return QTest::qWaitFor(condition, ms); };
    CHECK(install(root, "web-radio", argv[2], manifest("web-radio", "TestRadio.View").replace("order: 20", "order: 40")));

    ivx::ui::Shell shell;
    auto nodes = std::make_unique<Said>();
    auto* supervisor = nodes.get();
    shell.core.useNodes(std::move(nodes));
    CHECK(shell.discover(argv[3], argv[4], QString(argv[5]) + "/manifest.json"));
    // The library says it is test-radio's: under another name it is refused, and the shell runs on.
    auto found = shell.core.discoverPlugins({root}, run, [] { return ivx::Platform{{"ivx-view/1"}, {}, {}}; });
    CHECK(found.size() == 1 && found[0].reason.contains("another plugin") && shell.core.ids() == QStringList{"radio"});
    CHECK(QDir(root + "/web-radio").removeRecursively());
    auto text = manifest("test-radio", "TestRadio.View").replace("order: 20", "order: 40");
    text.replace("{id: card, kind: card}", "{id: card, kind: card}, {id: pane, kind: pane, folded: stays}");
    text += "version: 0.1.0\ndescription: a radio for the tests\nhosts: [radio.example]\nid: 77\nsettings:\n  - {key: loud, label: Louder at night}\nsystem: {folders: [state]}\n";
    CHECK(install(root, "test-radio", argv[2], text));
    Host host(argv[1], run + "/test-radio/ui.sock");
    CHECK(host.start(state("a", 1, "stopped")));
    found = shell.core.discoverPlugins({root}, run, [] { return ivx::Platform{{"ivx-view/1"}, {}, {}}; });
    CHECK(found.size() == 1 && found[0].outcome == ivx::PluginRead::Loaded);

    CHECK(shell.load() && QTest::qWaitForWindowExposed(shell.window));
    auto shown = [&](QQuickItem* item) { return item ? item->property("shown").toString() : QString("none"); };
    auto click = [&](const char* name) {
        auto* item = shell.item(name);
        if (!item || !item->isVisible()) return false;
        QTest::mouseClick(shell.window, Qt::LeftButton, {},
                          item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
        return true;
    };
    auto shot = [&](const char* name) {
        QTest::qWait(50);
        if (!out.isEmpty()) shell.window->grabWindow().save(out + "/" + name + ".png");
    };

    // Home: both cards.
    CHECK(wait([&] { return shown(shell.host.card("test-radio")) == "up|stopped|1"; }));
    CHECK(shell.host.card("test-radio")->parentItem() == shell.item("home.cards"));
    CHECK(wait([&] { return shell.inject("radio", 1, 100900000) && shown(shell.host.card("radio")) == "100.9 MHz"; }));
    shot("plugin-home");
    std::puts("PASS UI-PL-01 the plugin's card on Home, beside the FM fixture's");

    // Selected in the launcher, decided by L8, shown full.
    CHECK(click("launcher.test-radio") && wait([&] { return shell.host.active() == "test-radio.full"; }));
    CHECK(shown(shell.host.full()) == "up|stopped|1");
    host.tell("event " + state("a", 2, "playing"));
    CHECK(wait([&] { return shown(shell.host.full()) == "up|playing|2"; }));
    const auto generation = shell.core.generation("test-radio");
    host.kill();
    CHECK(wait([&] { return shown(shell.host.full()) == "away|playing|2"; }));
    shot("plugin-away");
    CHECK(shell.host.active() == "test-radio.full" && shell.core.generation("test-radio") == generation);
    CHECK(shell.core.state("radio") == State::Active);
    CHECK(host.start(state("b", 1, "playing")) && wait([&] { return shown(shell.host.full()) == "up|playing|1"; }, 6000));
    CHECK(click("launcher.home") && wait([&] { return shell.host.mode() == "home"; }));
    CHECK(wait([&] { return shown(shell.host.card("test-radio")) == "up|playing|1"; }));
    std::puts("PASS UI-PL-02 full through L8; its host killed and back, the presentation kept");

    // The left pane (IVX-HMI 20.11a), with a coloured box for its occupant: the four rectangles, full size, folded, gone.
    auto rect = [&](const char* name) {
        auto* item = shell.item(name);
        return item && item->isVisible() ? item->mapRectToScene(item->boundingRect()).toRect() : QRect();
    };
    auto laidOut = [&](QRect pane, QRect middle, QRect nina) {
        const bool ok = wait([&] { return rect("pane") == pane && rect("application") == middle && rect("persona") == nina &&
                                          rect("topBar") == QRect(middle.x(), 0, middle.width(), 62); });
        if (!ok) qCritical() << rect("pane") << rect("application") << rect("persona") << rect("topBar");
        const auto seen = shell.layout.descriptor();
        return ok && seen.pane == pane && seen.application == middle && shell.layout.application() == middle;
    };
    auto minimized = [&](bool yes) {
        yes ? shell.host.minimize() : shell.host.restore();
        return wait([&] { return shell.host.projection().appliedPersona == !yes; });
    };
    auto row = [&](bool shared) {  // whether the two cards share one; the one that is not there is the occupant's
        auto *a = shell.host.card("radio"), *b = shell.host.card("test-radio");
        return shared ? a && b && a->y() == b->y() : a && !b && a->width() == shell.item("home.cards")->width();
    };
    const QRect Nina(910, 0, 370, 400);
    CHECK(laidOut({}, {0, 62, 910, 338}, Nina) && wait([&] { return row(true); }));
    shell.host.setPane("test-radio", Size::Container);
    CHECK(laidOut({0, 0, 455, 400}, {455, 62, 455, 338}, Nina) && wait([&] { return row(false); }));
    QPointer<QQuickItem> box = shell.item("pane")->childItems().last();
    const auto seen = [&] { return box ? box->property("seen").toString() : "gone"; };
    CHECK(!shell.item("pane.arrows")->isVisible());  // a car has no mouse
    CHECK(box && box->size() == QSizeF(455, 400) && shown(box) == "up|playing|1" && seen() == "open");
    CHECK(shell.item("launcher.test-radio")->property("open").toBool() && !shell.item("launcher.radio")->property("open").toBool());
    // What a view is told of its size goes by the step, never by pixels: half beside a small Nina is the first step too.
    const auto room = [&](const QQuickItem* view) { return view->property("model").value<QObject*>()->property("room").toString(); };
    CHECK(room(box) == "third");
    shot("pane-nina-open");
    CHECK(minimized(true) && laidOut({0, 0, 640, 400}, {640, 62, 640, 338}, {}) && box->width() == 640 && room(box) == "third");
    shot("pane-nina-small");
    std::puts("PASS UI-PL-09 the left pane takes half of what Nina leaves, its occupant's card is not on Home");

    shell.host.setPane("test-radio", Size::Folded);
    CHECK(laidOut({}, {0, 62, 1280, 338}, {}) && seen() == "folded,hidden" && box->width() == 640);
    CHECK(box->property("past").toString().endsWith("open folded folded,hidden ") || box->property("past").toString().endsWith("folded folded,hidden "));
    CHECK(shell.item("launcher.test-radio")->property("open").toBool() && wait([&] { return row(true) && shown(shell.host.card("test-radio")) == "up|playing|1"; }));  // its card is on Home
    shot("pane-folded-nina-small");
    host.tell("event " + state("b", 2, "stopped"));
    CHECK(wait([&] { return shown(box) == "up|stopped|2"; }));  // it goes on
    CHECK(minimized(false) && laidOut({}, {0, 62, 910, 338}, Nina) && box->width() == 455);
    const auto same = box;
    shell.host.setPane("test-radio", Size::Container);
    CHECK(laidOut({0, 0, 455, 400}, {455, 62, 455, 338}, Nina) && same == box && box && seen() == "open");
    CHECK(click("launcher.radio") && wait([&] { return shell.host.active() == "radio.full"; }) && shell.host.full()->width() == 435 && shell.layout.middle() == "third");
    shot("pane-and-a-card");
    shell.host.settings();
    CHECK(wait([&] { return shell.host.mode() == "settings" && shell.host.configurable() == QStringList{"test-radio"}; }) && same == box && box);
    shell.host.home();
    CHECK(wait([&] { return shell.host.mode() == "home"; }));
    std::puts("PASS UI-PL-10 folded away it goes on and comes back as it was; a card and the settings open beside it");

    // Two fingers on it, sideways, ask for a size; one, or a pinch, or two that came down beside it, do not.
    QList<int> steps;
    int crosses = 0;
    const auto noted = QObject::connect(&shell.host, &ivx::ui::PresentationHost::paneStep, [&](int by) { steps << by; });
    const auto crossed = QObject::connect(&shell.host, &ivx::ui::PresentationHost::paneClosed, [&] { ++crosses; });
    std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice());
    QQmlComponent area(&shell.engine);
    area.setData("import QtQuick; MouseArea { anchors.fill: parent; property int lost: 0; onCanceled: ++lost }", {});
    std::unique_ptr<QObject> under(area.create());
    auto* touched = qobject_cast<QQuickItem*>(under.get());
    CHECK(touched);
    touched->setParentItem(box);
    const auto swipe = [&](QPoint a, QPoint b, QPoint wayA, QPoint wayB, bool two = true) {
        const auto before = steps.size();
        for (int i = 0; i <= 4; ++i) {
            auto touch = QTest::touchEvent(shell.window, screen.get());
            i ? touch.move(0, a + wayA * i / 4) : touch.press(0, a);
            if (two) i ? touch.move(1, b + wayB * i / 4) : touch.press(1, b);
        }
        if (two) QTest::touchEvent(shell.window, screen.get()).release(0, a + wayA).stationary(1);
        const bool early = steps.size() != before;  // a finger is still down
        two ? QTest::touchEvent(shell.window, screen.get()).release(1, b + wayB) : QTest::touchEvent(shell.window, screen.get()).release(0, a + wayA);
        return early ? 99 : steps.size() == before ? 0 : steps.last();
    };
    CHECK(swipe({200, 150}, {200, 250}, {120, 10}, {110, -5}) == 1 && !touched->property("pressed").toBool() && touched->property("lost") == 1);
    CHECK(swipe({200, 150}, {200, 250}, {-120, 10}, {-90, 0}) == -1);
    CHECK(swipe({200, 150}, {}, {-120, 0}, {}, false) == 0);
    CHECK(swipe({200, 150}, {260, 150}, {-120, 0}, {120, 0}) == 0);
    CHECK(swipe({200, 150}, {260, 150}, {60, 100}, {60, 100}) == 0);
    CHECK(swipe({200, 150}, {600, 150}, {120, 0}, {120, 0}) == 0);
    CHECK(swipe({200, 150}, {200, 250}, {120, 0}, {120, 0}) == 1 && steps == QList<int>({1, -1, 1}));
    under.reset();
    CHECK(QMetaObject::invokeMethod(box, "close") && wait([&] { return crosses == 1; }) && same == box && shell.layout.pane() == Size::Container);
    QObject::disconnect(noted);
    QObject::disconnect(crossed);
    std::puts("PASS UI-PL-12 two fingers on the pane ask for a size when they are lifted, and its cross for its end; nothing is decided");

    shell.host.setPane("test-radio", Size::Over);
    CHECK(wait([&] { return rect("pane") == QRect(0, 0, 910, 400) && box->width() == 910 && room(box) == "two_thirds"; }));
    CHECK(rect("application") == QRect(455, 62, 455, 338) && rect("persona") == Nina);  // it keeps its place, under it
    shot("pane-full");
    const auto sign = [&](const char* name) { return shell.item(name)->isVisible() ? rect(name) : QRect(); };
    CHECK(QRect(0, 0, 100, 60).contains(sign("pane.home")) && sign("pane.nina").isEmpty());
    CHECK(minimized(true) && wait([&] { return box->width() == 1280 && room(box) == "whole" && QRect(1180, 0, 100, 60).contains(sign("pane.nina")); }));
    shot("pane-full-nina-small");
    CHECK(click("pane.nina") && wait([&] { return box->width() == 910 && rect("persona") == Nina; }));
    int smaller = 0;
    const auto noticed = QObject::connect(&shell.host, &ivx::ui::PresentationHost::paneStep, [&](int by) { smaller += by; });
    CHECK(click("pane.home") && smaller == -1 && shell.layout.pane() == Size::Over);
    QObject::disconnect(noticed);
    const auto stack = shell.host.stack().size();
    QTest::mouseClick(shell.window, Qt::LeftButton, {}, rect("launcher.radio").center());
    QTest::qWait(200);
    CHECK(shell.host.mode() == "home" && shell.host.stack().size() == stack);  // nor does a finger reach it
    shell.host.setPane("test-radio", Size::Container);
    CHECK(wait([&] { return sign("pane.home").isEmpty() && sign("pane.nina").isEmpty(); }));
    CHECK(shell.core.setEnabled("test-radio", false) && laidOut({}, {0, 62, 910, 338}, Nina) && !box);
    CHECK(shell.core.setEnabled("test-radio", true) && laidOut({0, 0, 455, 400}, {455, 62, 455, 338}, Nina));
    shell.host.setPane({}, Size::Container);
    CHECK(laidOut({}, {0, 62, 910, 338}, Nina) && wait([&] { return shown(shell.host.card("test-radio")) == "up|playing|1"; }));
    CHECK(shell.item("pane")->childItems().size() == 1);
    std::puts("PASS UI-PL-11 over the middle too, with a sign for Home and one for Nina; an occupant that is off leaves no hole; left, its card is on Home again");

    // Somebody answers for the pane: its plugin is asked for there, from its tab, and an answer waits for the finger.
    using Presentation = ivx::ui::PresentationHost;
    CHECK(click("launcher.test-radio") && wait([&] { return shell.host.active() == "test-radio.full"; }));  // nobody does
    CHECK(room(shell.host.full()) == "two_thirds" && minimized(true) && wait([&] { return room(shell.host.full()) == "whole"; }) && minimized(false) && wait([&] { return room(shell.host.full()) == "two_thirds"; }));
    QStringList asked;
    int turned = 0;
    const auto asks = QObject::connect(&shell.host, &Presentation::paneAsked, [&](const QString& who) { asked << who; });
    const auto turns = QObject::connect(&shell.host, &Presentation::paneTurned, [&] { ++turned; });
    const auto inStack = [&] {
        for (const auto& card : shell.host.stack()) if (card.toMap()["feature"] == "test-radio") return true;
        return false;
    };
    CHECK(inStack());
    shell.host.setPane("test-radio", Size::Container);
    CHECK(laidOut({0, 0, 455, 400}, {455, 62, 455, 338}, Nina) && wait([&] { return !inStack() && shell.host.mode() == "home"; }));
    CHECK(click("launcher.test-radio") && asked == QStringList{"test-radio"} && turned == 0);
    QTest::qWait(200);
    CHECK(shell.host.mode() == "home" && !inStack());
    const QPoint middle(650, 380), pane(200, 200);
    QTest::mousePress(shell.window, Qt::LeftButton, {}, pane);
    shell.host.setPane("test-radio", Size::Folded);
    QTest::qWait(200);
    CHECK(turned == 0 && shell.layout.pane() == Size::Container);
    QTest::mouseRelease(shell.window, Qt::LeftButton, {}, pane);
    CHECK(wait([&] { return shell.layout.pane() == Size::Folded; }));
    QTest::touchEvent(shell.window, screen.get()).press(0, middle);
    CHECK(turned == 1);
    shell.host.setPane("test-radio", Size::Container);
    QTest::qWait(200);
    CHECK(shell.layout.pane() == Size::Folded);
    shell.host.setPane("test-radio", Size::Over, true);  // this one does not wait
    CHECK(wait([&] { return shell.layout.pane() == Size::Over; }));
    QTest::touchEvent(shell.window, screen.get()).release(0, middle);
    QTest::qWait(200);
    CHECK(shell.layout.pane() == Size::Over);  // nor does the one it replaced come after it
    QObject::disconnect(asks);
    QObject::disconnect(turns);
    shell.host.setPane({}, Size::Folded);
    CHECK(laidOut({}, {0, 62, 910, 338}, Nina) && wait([&] { return shown(shell.host.card("test-radio")) == "up|playing|1"; }));
    std::puts("PASS UI-PL-13 its tab asks for the pane when somebody answers for it; no size changes under a finger, but one that may not wait");

    // Settings: one card per plugin that has some; Configure, on Live's Plugins card (plugins/settings), leads to it.
    shell.host.settings();
    CHECK(wait([&] { return shell.host.mode() == "settings" && shell.host.configurable() == QStringList{"test-radio"}; }));
    CHECK(shell.item("settings")->isVisible() && !shell.item("home")->isVisible() && !shell.host.card("test-radio"));
    CHECK(wait([&] { return supervisor->of("test-radio").settings; }));
    const auto one = supervisor->of("test-radio");
    CHECK(one.state == "ready" && one.version == "0.1.0" && one.why.isEmpty() && !one.process);
    CHECK(one.category == "services" && one.about == "a radio for the tests" && supervisor->all.size() == 1);  // it names no branch, and reaches outside
    QTest::qWait(100);
    shot("plugin-settings");
    auto* theirs = shell.item("test-radio.head");
    CHECK(theirs && theirs->parentItem()->scale() == 0.75);  // Live's size, across the whole page
    CHECK(qRound(theirs->parentItem()->width() * 0.75) == qRound(shell.item("settings.cards")->width()));
    supervisor->pluginAsked("test-radio", true);
    CHECK(wait([&] { return shell.item("settings.mark")->isVisible(); }));
    CHECK(shell.item("settings.mark")->y() == theirs->parentItem()->y());
    auto* page = shell.item("settings.page");
    page->setProperty("contentY", 7);
    CHECK(wait([&] { return !shell.item("settings.mark")->isVisible(); }));
    CHECK(page->property("contentY") == 7);  // the outline goes, the page stays

    // The dials there (IVX-HMI 20.8). A few of the catalog's controls are put into the plugin's card.
    using ivx::Dial;
    QQmlComponent few(&shell.engine);
    few.setData(R"(import QtQuick
        import IVX.Catalog as C
        Column {
            property string did
            spacing: 10
            Row {
                spacing: 30
                C.Choice { width: 200; objectName: "few.choice"; options: ["a", "b"]; value: "a"; onChosen: key => { did += "chose " + key + " "; value = key } }
            }
            C.Slider {}
            C.Switch { objectName: "few.switch"; onToggled: now => { did += "switched "; on = now } }
            C.Button { objectName: "few.off"; text: "Off"; enabled: false; onPressed: did += "no " }
            C.Button { visible: false; text: "Hidden"; onPressed: did += "no " }
        })", {});
    auto* controls = qobject_cast<QQuickItem*>(few.create());
    CHECK(controls);
    auto* card = theirs->parentItem();
    controls->setParentItem(card);
    controls->setPosition({20, 60});
    QTest::qWait(50);
    const auto turn = [&](Dial move) { shell.dials.turn(move); };
    const auto did = [&] { return controls->property("did").toString(); };
    const auto stands = [&](const QQuickItem* item, qreal around = 0) {
        const auto* mark = shell.item("settings.mark");
        return item && shell.host.marked() == item && mark->isVisible() &&
               mark->mapRectToScene(mark->boundingRect()) == item->mapRectToScene(item->boundingRect()).adjusted(-around, -around, around, around);
    };
    turn(Dial::LeftPressed);
    CHECK(!shell.host.marked() && !shell.item("settings.mark")->isVisible());  // nothing to go into
    turn(Dial::RightForward);
    CHECK(stands(card));
    turn(Dial::RightBack);
    CHECK(stands(card));
    supervisor->pluginAsked("test-radio", true);  // Configure: the dial stands at the card it leads to
    QTest::qWait(2000);
    CHECK(stands(card) && shell.host.mode() == "settings");  // longer than the outline of Configure alone
    turn(Dial::RightForward);
    CHECK(stands(card));
    turn(Dial::LeftPressed);
    CHECK(stands(shell.item("few.choice.a"), 6));
    shot("dials-settings-control");
    turn(Dial::RightForward);
    turn(Dial::LeftPressed);
    CHECK(stands(shell.item("few.choice.b"), 6) && did() == "chose b ");
    turn(Dial::RightForward);
    CHECK(stands(shell.item("few.switch"), 6));  // past the slider
    turn(Dial::LeftPressed);
    turn(Dial::LeftPressed);
    CHECK(did() == "chose b switched switched ");
    turn(Dial::RightForward);
    turn(Dial::RightForward);
    CHECK(stands(shell.item("few.off"), 6));
    turn(Dial::LeftPressed);
    CHECK(did() == "chose b switched switched ");
    turn(Dial::RightPressed);
    CHECK(stands(card) && shell.host.mode() == "settings");
    turn(Dial::LeftPressed);
    delete controls;  // the control it stands on goes: it is at the card, and the next turn finds what is there
    QTest::qWait(50);
    CHECK(shell.host.marked() == card);
    turn(Dial::RightForward);
    turn(Dial::RightForward);
    CHECK(click("test-radio.head") && !shell.host.marked());  // a finger takes the mark away
    turn(Dial::RightForward);
    CHECK(shell.host.marked() == card);
    turn(Dial::RightPressed);
    CHECK(wait([&] { return shell.host.mode() == "home"; }) && !shell.host.marked());
    CHECK((shell.host.settings(), wait([&] { return shell.host.mode() == "settings" && shell.host.configurable().size() == 1; })));
    CHECK(!shell.host.marked());
    turn(Dial::RightPressed);
    CHECK(wait([&] { return shell.host.mode() == "home"; }));
    CHECK((shell.host.settings(), wait([&] { return shell.host.mode() == "settings" && shell.host.configurable().size() == 1; })));
    std::puts("PASS UI-PL-05 the dials on the settings page: cards, into one, its controls, out again");

    // A page (ivi-core/web/Page.qml) in that card: what it is told, and when both dials are its own. Another card is before it.
    QQmlComponent plain(&shell.engine);
    plain.setData("import QtQuick\nItem { width: 100; height: 40 }", {});
    std::unique_ptr<QObject> before(plain.create());
    auto* other = qobject_cast<QQuickItem*>(before.get());
    CHECK(other);
    other->setParentItem(shell.item("settings.cards"));
    other->stackBefore(shell.item("test-radio.head")->parentItem());
    QTest::qWait(50);
    turn(Dial::RightForward);
    turn(Dial::RightForward);
    QPointer<QQuickItem> frame = shell.host.marked();
    CHECK(frame && frame->property("content").value<QQuickItem*>());
    const auto own = frame->property("content");
    QQmlComponent of(qmlEngine(shell.window));
    of.setData("import QtQuick\nimport IVX.Catalog\nContent { property bool dials: false; property rect mark; property point rest: Qt.point(1, 1); property string told\n"
               "function dial(which: string, by: int) { told += which + by + ' ' } }", {});
    std::unique_ptr<QObject> made(of.createWithInitialProperties({{"model", frame->property("model")}}));
    auto* paged = qobject_cast<QQuickItem*>(made.get());
    if (!paged) qCritical() << of.errorString();
    CHECK(paged);
    paged->setParentItem(frame);
    paged->setY(40);
    CHECK(frame->setProperty("content", QVariant::fromValue(paged)));
    const auto told = [&] { const auto t = paged->property("told").toString(); paged->setProperty("told", ""); return t; };
    const auto gain = [&] { return qRound(shell.audio.baseGain() * 100); };
    const int loud = gain();
    for (const auto move : {Dial::LeftPressed, Dial::RightForward, Dial::RightBack, Dial::LeftPressed, Dial::LeftBack}) turn(move);
    CHECK(told() == "in0 right1 right-1 left0 " && wait([&] { return gain() == loud - 5; }));
    turn(Dial::LeftForward);
    CHECK(wait([&] { return gain() == loud; }));
    paged->setProperty("mark", QRectF(5, 10, 100, 30));
    emit shell.host.markedChanged();
    CHECK(shell.host.markedAt() == QRectF(5 * 0.75, frame->y() + 50 * 0.75, 100 * 0.75, 30 * 0.75));
    paged->setProperty("rest", QPointF(0, 0));
    turn(Dial::RightForward);  // nothing is after it
    CHECK(told().isEmpty() && shell.host.marked() == frame);
    turn(Dial::RightBack);
    CHECK(told() == "out0 " && shell.host.marked() == other);
    turn(Dial::RightForward);
    CHECK(told() == "in1 ");
    paged->setProperty("dials", true);  // touched
    for (const auto move : {Dial::LeftForward, Dial::LeftBack, Dial::RightPressed, Dial::RightForward}) turn(move);
    CHECK(told() == "left1 left-1 right0 right1 " && gain() == loud && shell.host.mode() == "settings");
    shell.experience->call(true);
    CHECK(wait([&] { return shell.host.projection().dials == ivx::experience::Dials::None; }));
    for (const auto move : {Dial::RightForward, Dial::LeftForward}) turn(move);
    CHECK(told().isEmpty() && wait([&] { return gain() == loud + 5; }));
    shell.experience->call(false);
    turn(Dial::LeftBack);
    CHECK(told() == "left-1 ");
    paged->setProperty("dials", false);
    turn(Dial::LeftBack);
    CHECK(told().isEmpty() && wait([&] { return gain() == loud; }));
    frame->setProperty("content", own);
    paged->setParentItem(nullptr);
    shell.host.unmark();
    // Right pressed leads out of the settings at once: there was no going into the page.
    CHECK(frame->setProperty("content", QVariant::fromValue(paged)));
    turn(Dial::RightForward);
    turn(Dial::RightForward);
    CHECK(shell.host.marked() == frame);
    turn(Dial::RightPressed);
    frame->setProperty("content", own);
    CHECK(wait([&] { return shell.host.mode() == "home"; }));
    CHECK((shell.host.settings(), wait([&] { return shell.host.mode() == "settings" && shell.host.configurable().size() == 1; })));
    std::puts("PASS UI-PL-08 the dials in a page: the right one is its, both while it asks for both, none in a call");

    // The supervisor's word on the plugin's process comes before what the plugin itself says.
    const auto reads = [&](const char* state, const char* why) {
        const auto now = [&] { return supervisor->of("test-radio"); };
        if (wait([&] { return now().state == state && now().why == why; }, 2000)) return true;
        qCritical() << now().state << now().why;
        return false;
    };
    CHECK(reads("ready", ""));
    supervisor->processes({{77, {true, 4, false}}, {78, {true, 9, true}}});
    CHECK(reads("stopped", "It failed 4 times."));
    shot("plugin-stopped");
    CHECK(supervisor->of("test-radio").process);
    supervisor->pluginAsked("test-radio", false);
    CHECK(wait([&] { return supervisor->restarted == std::vector<uint32_t>{77}; }));
    supervisor->processes({{77, {true, 5, true}}});
    CHECK(reads("stopped", "It failed 5 times, the last time because it used more memory than it may."));
    shot("plugin-stopped-memory");
    supervisor->processes({{77, {true, 1, false}}});
    CHECK(reads("stopped", "It failed once."));
    supervisor->processes({{77, {true, 0, false}}});
    CHECK(reads("stopped", ""));
    supervisor->processes({{77, {false, 0, true}}});
    CHECK(reads("ready", ""));  // Live has no word for that
    supervisor->processes({});
    CHECK(reads("ready", ""));
    std::puts("PASS UI-PL-06 a plugin that the supervisor stopped: how often it failed, its memory, and Restart");

    supervisor->attached(77, "a", "Made for a <b>newer</b> Nina.");
    const auto nina = reads;
    CHECK(nina("Nina does not take it", "Made for a <b>newer</b> Nina."));
    shot("plugin-nina-refuses");
    supervisor->processes({{77, {true, 4, false}}});  // the supervisor's word goes first
    CHECK(nina("stopped", "It failed 4 times."));
    supervisor->processes({});
    CHECK(nina("Nina does not take it", "Made for a <b>newer</b> Nina."));
    supervisor->attached(77, "a", "");
    CHECK(nina("ready", ""));
    std::puts("PASS UI-PL-07 a plugin that Nina does not take: her words, under what the supervisor says");

    CHECK(shell.core.setEnabled("test-radio", false) && wait([&] { return shell.host.configurable().isEmpty(); }));
    CHECK(reads("off", "") && !supervisor->of("test-radio").settings && shell.host.mode() == "settings");
    CHECK(shell.core.setEnabled("test-radio", true) && wait([&] { return shell.host.configurable().size() == 1; }));
    CHECK(click("launcher.test-radio") && wait([&] { return shell.host.active() == "test-radio.full"; }));
    CHECK((shell.host.settings("test-radio"), wait([&] { return shell.host.mode() == "settings"; })));
    CHECK((shell.host.close(), wait([&] { return shell.host.active() == "test-radio.full"; })));  // back to what was there
    CHECK(click("launcher.home") && wait([&] { return shown(shell.host.card("test-radio")) == "up|playing|1"; }));
    std::puts("PASS UI-PL-04 the settings page: a card per plugin with settings, Configure, and back; what the Plugins card is told");

    // Gone from the device: refused at activation, in words, and only this one.
    CHECK(shell.core.setEnabled("test-radio", false) && wait([&] { return shell.core.state("test-radio") == State::Disabled; }));
    CHECK(wait([&] { return !shell.host.card("test-radio"); }) && shell.core.state("radio") == State::Active);
    CHECK(shell.core.setEnabled("test-radio", true));
    CHECK(wait([&] { return shown(shell.host.card("test-radio")) == "up|playing|1"; }));
    std::puts("PASS UI-PL-03 disabled and enabled again without a trace of the first time");
}
