// The top bar's menus that open in place (ivx-docs IVX-HMI-BAR): a launcher with views widens to the right into an ellipse with
// a button for each, one ellipse at a time; a view's button, and Nina's word for it, open that view, and the page is told which.
// Four plugins of the tests stand in: a plain one, one with its own page and three views (as Agenda), one with a default view
// and no page of its own (as Cabin), and one whose page is a view of the second's, with no launcher and no card (as Timers).
#include "Shell.h"
#include "Nodes.h"
#include "Support.h"
#include <QGuiApplication>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <cstdio>
#include <cstdlib>
#include <optional>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

using Outcome = ivx::Screen::Outcome;

struct Said : Nodes {
    void screen(const ivx::Screen& now) override { stands = now; }
    ivx::Screen stands;  // as Nina is told
};

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 5);
    const auto root = qEnvironmentVariable("TEST_TMPDIR") + "/plugins";
    const auto out = qEnvironmentVariable("OUT");
    auto wait = [](auto condition, int ms = 4000) { return QTest::qWaitFor(condition, ms); };
    const auto plugin = [&](const QByteArray& name, const QByteArray& module, const char* library, const QByteArray& title, int order,
                            const QByteArray& views, bool card) {
        auto text = manifest(name, module).replace("Test radio", title).replace("order: 20", "order: " + QByteArray::number(order));
        if (!card) text.replace(", {id: card, kind: card}", "");
        return install(root, name, library, text.replace("  presentations:", views + "  presentations:"));
    };
    CHECK(plugin("test-radio", "TestRadio.View", argv[1], "Radio", 20, "", true));
    CHECK(plugin("test-music", "TestMusic.View", argv[2], "Agenda", 30,
                 "  views:\n    - {id: calendar, name: Calendar, icon: calendar}\n    - {id: todo, name: To-do, icon: todo}\n    - {id: notes, name: Notes, icon: notes}\n", true));
    CHECK(plugin("test-navigation", "TestNavigation.View", argv[3], "Cabin", 40,
                 "  views: [{id: seats, name: Seats, icon: seats}, {id: doors, name: Doors, icon: doors}, {id: charging, name: Charging, icon: charging}]\n"
                 "  default_view: seats\n", false));
    CHECK(plugin("test-plain", "TestPlain.View", argv[4], "Timers", 50,
                 "  launcher: false\n  view_of: {plugin: test-music, id: timers, name: Timers, icon: timer}\n", false));

    ivx::ui::Shell shell;
    auto nodes = std::make_unique<Said>();
    auto* said = nodes.get();
    shell.core.useNodes(std::move(nodes));
    for (const auto& read : shell.core.discoverPlugins({root}, [] { return ivx::Platform{{"ivx-view/1"}, {}, {}}; })) {
        if (read.outcome != ivx::PluginRead::Loaded) qCritical() << read.reason;
        CHECK(read.outcome == ivx::PluginRead::Loaded);
    }
    CHECK(shell.appearance.choose("light"));  // the plugins begin by day (IVX-HMI-DAY): MB-01 looks at what their views are given
    CHECK(shell.load() && QTest::qWaitForWindowExposed(shell.window));
    auto& host = shell.host;
    const auto rect = [&](const QString& name) {
        auto* item = shell.item(name);
        return item && item->isVisible() ? item->mapRectToScene(item->boundingRect()).toRect() : QRect();
    };
    const auto click = [&](const QString& name) {
        const auto at = rect(name);
        if (at.isEmpty()) return false;
        QTest::mouseClick(shell.window, Qt::LeftButton, {}, at.center());
        return true;
    };
    const auto shot = [&](const char* name) {
        QTest::qWait(50);
        if (!out.isEmpty()) shell.window->grabWindow().save(out + "/" + name + ".png");
    };
    const auto tab = [&](const char* id) { return shell.item(QString("launcher.") + id); };
    const auto expanded = [&](const char* id) { return tab(id)->property("expanded").toBool(); };
    // Its width has come to rest: as wide as its own button, and its views while it is open.
    const auto settled = [&](const char* id) {
        return wait([&] {
            auto* t = tab(id);
            const auto views = shell.item(QString("launcher.") + id + ".views");
            const qreal want = expanded(id) ? views->implicitWidth() : 0;
            return t->property("opened").toReal() == want;
        });
    };
    const auto lit = [&](const QString& name) {
        auto* item = shell.item("launcher." + name);
        return item && item->property("color").value<QColor>() == QColor("#cb4b16");
    };
    const auto near = [](int a, int b) { return std::abs(a - b) <= 1; };  // of places rounded to whole pixels
    const auto told = [&] {  // which view the page that is shown is told
        auto* full = host.full();
        auto* model = full ? full->property("model").value<QObject*>() : nullptr;
        return model ? model->property("view").toString() : QString("none");
    };
    const auto opens = [&](const char* presentation, const char* view) {
        const bool ok = wait([&] { return host.active() == presentation && host.view(QString(presentation).section('.', 0, 0)) == view && told() == view; });
        if (!ok) qCritical() << host.active() << host.views() << told();
        return ok;
    };

    // What the System UI reads of the manifests.
    const auto& apps = shell.features.snapshot();
    const auto* agenda = apps.find("test-music");
    const auto* cabin = apps.find("test-navigation");
    CHECK(agenda && cabin && apps.find("test-plain") && apps.find("test-radio")->views.isEmpty());
    QStringList names;
    for (const auto& v : agenda->views) names << v.id + ":" + v.presentation + ":" + v.view;
    CHECK(names == QStringList({"calendar:test-music.full:calendar", "todo:test-music.full:todo", "notes:test-music.full:notes", "timers:test-plain.full:"}));
    CHECK(agenda->defaultView.isEmpty() && cabin->defaultView == "seats" && cabin->views.size() == 3 && apps.find("test-plain")->viewOf == "test-music");
    CHECK(wait([&] { return host.card("test-music") && host.card("test-radio"); }) && !host.card("test-plain") && !host.card("test-navigation"));
    CHECK(tab("test-plain") && !tab("test-plain")->isVisible() && tab("test-navigation")->isVisible());
    {   // a view begun by day: its model and the catalog's Look in its engine say so, and follow
        auto* card = host.card("test-music");
        auto* model = card->property("model").value<QObject*>();
        auto* look = qmlEngine(card) ? qmlEngine(card)->singletonInstance<QObject*>("IVX.Catalog", "Look") : nullptr;
        CHECK(model && look && model->property("mode") == "day" && look->property("mode") == "day");
        CHECK(shell.appearance.choose("auto") && model->property("mode") == "night" && look->property("mode") == "night");
    }
    std::puts("PASS MB-01 views in the order written, another plugin's page last; a view of another has no launcher and no card on Home");

    // Nina small, as the bar is drawn for (1280 wide, IVX-HMI-BAR §2): beside her panel the row scrolls to what is pressed.
    host.minimize();
    CHECK(wait([&] { return !host.projection().appliedPersona && rect("topBar").width() == 1280; }));
    // Closed, every launcher is as before; the plain one stays so throughout.
    for (const char* id : {"test-radio", "test-music", "test-navigation"}) CHECK(!expanded(id) && !shell.item(QString("launcher.") + id + ".views")->isVisible());
    const auto radio = rect("launcher.test-radio"), music = rect("launcher.test-music"), navigation = rect("launcher.test-navigation"), settings = rect("launcher.settings");
    CHECK(music.width() == rect("launcher.test-music.self").width() + 8 && music.height() == 42);
    shot("menus-closed");

    // Agenda pressed: its own page, its icon and name lit as one of five buttons; it widens to the right, the others slide right.
    CHECK(click("launcher.test-music") && opens("test-music.full", "") && expanded("test-music") && settled("test-music"));
    const auto open = rect("launcher.test-music");
    CHECK(open.x() == music.x() && open.width() > music.width() + 4 * 60 && rect("launcher.test-radio") == radio);
    CHECK(near(rect("launcher.test-navigation").x() - navigation.x(), open.width() - music.width()));
    CHECK(near(rect("launcher.settings").x() - settings.x(), open.width() - music.width()));
    for (const char* view : {"calendar", "todo", "notes", "timers"}) CHECK(open.contains(rect(QString("launcher.test-music.") + view)) && !lit(QString("test-music.") + view));
    CHECK(lit("test-music.self") && tab("test-music")->property("color").value<QColor>() == QColor("#24cb4b16"));  // a faint fill, not the accent
    shot("menus-agenda");
    std::puts("PASS MB-02 a launcher with views widens into an ellipse with a button for each; Agenda opens its own page, lit as one of them");

    // A view's button opens that view; its page is told which; Agenda again comes back to its own page.
    CHECK(click("launcher.test-music.calendar") && opens("test-music.full", "calendar") && lit("test-music.calendar") && !lit("test-music.self"));
    CHECK(expanded("test-music") && host.mode() == "full");
    shot("menus-agenda-calendar");
    CHECK(click("launcher.test-music.notes") && opens("test-music.full", "notes") && lit("test-music.notes") && !lit("test-music.calendar"));
    CHECK(click("launcher.test-music.self") && opens("test-music.full", "") && lit("test-music.self") && !lit("test-music.notes"));
    std::puts("PASS MB-03 a view's button opens its view and the page is told; Agenda pressed again, from any of its views, is its own page");

    // Another plugin's page as a view: Agenda's ellipse stays open with it lit.
    CHECK(click("launcher.test-music.timers") && opens("test-plain.full", "") && expanded("test-music") && lit("test-music.timers") && !lit("test-music.self"));
    CHECK(host.full() && host.full()->property("model").value<QObject*>() && settled("test-music") && rect("launcher.test-music") == open);
    shot("menus-agenda-timers");
    CHECK(click("launcher.test-music.self") && opens("test-music.full", "") && lit("test-music.self") && !lit("test-music.timers"));
    std::puts("PASS MB-04 a page that is another's view opens from its button, that ellipse open and it lit; Agenda's own again from it");

    // Cabin: no page of its own; a press opens its default view, its name the ellipse's title before a thin line; Agenda's closes.
    CHECK(click("launcher.test-navigation") && opens("test-navigation.full", "seats") && expanded("test-navigation") && !expanded("test-music"));
    CHECK(settled("test-music") && settled("test-navigation") && rect("launcher.test-music") == music);
    CHECK(lit("test-navigation.seats") && !lit("test-navigation.self") && !lit("test-navigation.doors"));
    const auto line = shell.item("launcher.test-navigation.views")->childItems().first();
    CHECK(line->isVisible() && line->width() < 3 && !shell.item("launcher.test-music.views")->childItems().first()->isVisible());
    shot("menus-cabin");
    CHECK(click("launcher.test-navigation.doors") && opens("test-navigation.full", "doors") && lit("test-navigation.doors") && !lit("test-navigation.seats"));
    CHECK(click("launcher.test-navigation.self") && opens("test-navigation.full", "seats") && lit("test-navigation.seats"));
    std::puts("PASS MB-05 a plugin with a default view opens on it, its name a title; pressed again, on it again; the other ellipse closes");

    // Another launcher, Home or Settings closes the ellipse; the plain launcher is as it was, its own way of being lit too.
    CHECK(click("launcher.test-radio") && wait([&] { return host.active() == "test-radio.full"; }) && !expanded("test-navigation") && settled("test-navigation"));
    CHECK(rect("launcher.test-navigation") == navigation && rect("launcher.test-radio") == radio && lit("test-radio") && !lit("test-radio.self"));
    CHECK(tab("test-radio")->property("views").toList().isEmpty() && !shell.item("launcher.test-radio.views")->isVisible());
    CHECK(click("launcher.test-music") && opens("test-music.full", "") && click("launcher.home") && wait([&] { return host.mode() == "home"; }) && !expanded("test-music"));
    CHECK(click("launcher.test-music") && opens("test-music.full", "") && expanded("test-music") && click("launcher.settings") && wait([&] { return host.mode() == "settings"; }) && !expanded("test-music"));
    CHECK(settled("test-music") && rect("launcher.test-music") == music);
    std::puts("PASS MB-06 another launcher, Home or Settings closes the ellipse; a launcher without views is unchanged");

    // The widening moves, 0.28 s; with reduced motion asked for it is there at once.
    QList<int> widths;
    const auto noted = QObject::connect(tab("test-music"), &QQuickItem::widthChanged, [&] { widths << qRound(tab("test-music")->width()); });
    CHECK(click("launcher.test-music") && opens("test-music.full", "") && settled("test-music"));
    CHECK(widths.size() > 3 && near(widths.last(), open.width()));
    CHECK(click("launcher.home") && wait([&] { return host.mode() == "home"; }) && settled("test-music"));
    shell.item("topBar")->setProperty("reducedMotion", true);
    widths.clear();
    CHECK(click("launcher.test-music") && wait([&] { return expanded("test-music"); }));
    CHECK(widths.size() == 1 && near(widths.first(), open.width()) && opens("test-music.full", ""));
    QObject::disconnect(noted);
    shell.item("topBar")->setProperty("reducedMotion", false);
    std::puts("PASS MB-07 the ellipse widens in steps; with reduced motion asked for, at once");

    // Nina's word for the screen: a view by its own name opens as its button would, the bar as for a press.
    const auto ask = [&](const char* word) {
        std::optional<Outcome> got;
        shell.core.screenAsked({ivx::Screen::Wish::Show, word}, [&](Outcome outcome, const ivx::Screen&) { got = outcome; });
        wait([&] { return got.has_value(); });
        return got.value_or(Outcome::NotSeen);
    };
    CHECK(ask("the calendar") == Outcome::Done && opens("test-music.full", "calendar") && lit("test-music.calendar") && expanded("test-music"));
    CHECK(ask("calendar") == Outcome::Done && ask("the To-do") == Outcome::Done && opens("test-music.full", "todo") && lit("test-music.todo"));
    CHECK(ask("seats") == Outcome::Done && opens("test-navigation.full", "seats") && expanded("test-navigation") && !expanded("test-music"));
    CHECK(ask("Doors") == Outcome::Done && opens("test-navigation.full", "doors"));
    CHECK(ask("cabin") == Outcome::Done && opens("test-navigation.full", "seats"));  // its name: as its launcher
    CHECK(ask("timers") == Outcome::Done && opens("test-plain.full", "") && expanded("test-music") && lit("test-music.timers") && !expanded("test-navigation"));
    CHECK(ask("agenda") == Outcome::Done && opens("test-music.full", "") && lit("test-music.self"));
    CHECK(ask("the garage") == Outcome::NoSuchApp && host.active() == "test-music.full");
    bool timers = false;
    for (const auto& one : said->stands.apps) timers |= one.id == "test-plain" && one.name == "Timers";
    CHECK(timers);  // she is told of it as before
    std::puts("PASS MB-08 Nina names a view, \"the calendar\", \"seats\", \"timers\": it opens as by its button, the ellipse with it lit");

    // With Nina small the bar is 1280 wide: either ellipse fits there beside the clock and her orb.
    for (const char* id : {"test-music", "test-navigation"}) {
        CHECK(click("launcher.home") && wait([&] { return host.mode() == "home" && !expanded("test-music"); }) && settled("test-music"));
        if (!(click(QString("launcher.") + id) && wait([&] { return expanded(id); }) && settled(id))) qCritical() << host.mode() << host.active() << rect(QString("launcher.") + id);
        CHECK(expanded(id) && settled(id));
        CHECK(rect("launchers").contains(rect(QString("launcher.") + id)) && rect("launchers").contains(rect("launcher.settings")));
        CHECK(rect("orb").x() > rect("launchers").right() && rect("clock").x() > rect("orb").right() && rect("clock").right() <= 1280);
    }
    shot("menus-cabin-wide");
    std::puts("PASS MB-09 the bar fits 1280 with either ellipse open, beside the clock and Nina's orb");
    return 0;
}
