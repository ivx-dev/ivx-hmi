// The top bar's menus (ivx-docs IVX-HMI-BAR, IVX-HMI-VIEW §4): a plugin's menu is a tree; its launcher widens to the right into an
// ellipse with one level's nodes, the levels passed before them as breadcrumbs; its own button goes back to the root, and at the
// root changes nothing; while one is open the other launchers show their icons alone. A node's button, and Nina's word for it, open
// it, and the page is told its path. Four plugins of the tests stand in: a plain one, one with its own page and a tree (as Agenda,
// its calendar with a day, a week and a month), one without a page of its own whose charging has none either (as Cabin), and one
// whose page is a node of the second's, with no launcher and no card (as Timers). And each view is given the colour scheme.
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

// The lines of the log on what follows a deed of hers.
QStringList attentions;
QtMessageHandler before = nullptr;
void hears(QtMsgType type, const QMessageLogContext& at, const QString& line) {
    if (line.startsWith("ivx-system-ui: attention: ")) attentions << line.mid(26);
    before(type, at, line);
}

struct Said : Nodes {
    void screen(const ivx::Screen& now) override { stands = now; }
    ivx::Screen stands;  // as Nina is told
};

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    before = qInstallMessageHandler(hears);
    CHECK(argc == 7);
    const auto root = qEnvironmentVariable("TEST_TMPDIR") + "/plugins";
    const auto out = qEnvironmentVariable("OUT");
    auto wait = [](auto condition, int ms = 4000) { return QTest::qWaitFor(condition, ms); };
    const auto plugin = [&](const QByteArray& name, const QByteArray& module, const char* library, const QByteArray& title, int order,
                            const QByteArray& views, bool card) {
        auto text = manifest(name, module).replace("Test radio", title).replace("order: 20", "order: " + QByteArray::number(order));
        if (!card) text.replace(", {id: card, kind: card}", "");
        if (name == "test-radio") text.replace("{id: card, kind: card}", "{id: card, kind: card}, {id: pane, kind: pane, folded: stays}");  // the left window's, in MB-16
        return install(root, name, library, text.replace("  presentations:", views + "  presentations:"));
    };
    CHECK(plugin("test-radio", "TestRadio.View", argv[1], "Radio", 20, "", true));
    CHECK(plugin("test-music", "TestMusic.View", argv[2], "Agenda", 30,
                 "  menu:\n    items:\n"
                 "      - {id: calendar, name: Calendar, icon: calendar, items: [{id: day, name: Day}, {id: week, name: Week}, {id: month, name: Month}]}\n"
                 "      - {id: todo, name: To-do, icon: todo}\n      - {id: notes, name: Notes, icon: notes}\n", true));
    CHECK(plugin("test-navigation", "TestNavigation.View", argv[3], "Cabin", 40,
                 "  configure: schedule\n  menu:\n    card: false\n    items:\n"
                 "      - {id: seats, name: Seats, icon: seats, items: [{id: driver, name: Driver}, {id: passenger, name: Passenger}]}\n"
                 "      - {id: doors, name: Doors, icon: doors}\n"
                 "      - {id: charging, name: Charging, icon: charging, card: false, items: [{id: limit, name: Limit}, {id: schedule, name: Schedule}]}\n", false));
    CHECK(plugin("test-plain", "TestPlain.View", argv[4], "Timers", 50,
                 "  launcher: false\n  menu_of: {plugin: test-music, id: timers, name: Timers, icon: timer}\n", false));

    CHECK(install(root, "test-settings", argv[5], manifest("test-settings", "TestSettings.View", "settings:\n  - {key: loud, label: Louder at night}\nsystem: {folders: [state]}\n").replace("Test radio", "Nina")
                      .replace("  presentations: [{id: full, kind: full}, {id: card, kind: card}]",
                               "  launcher: false\n  menu: {card: false, items: [{id: nina, name: Nina, icon: person}, {id: plugins, name: Plugins, icon: app}, {id: system, name: System, icon: wrench}]}\n"
                               "  presentations: [{id: page, kind: settings}]")));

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
    // Its width has come to rest: as wide as its own button, and its level while it is open.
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
        return item && item->isVisible() && item->property("color").value<QColor>() == QColor("#cb4b16");
    };
    const auto seen = [&](const QString& name) { return !rect("launcher." + name).isEmpty(); };
    const auto named = [&](const char* id) { auto* n = shell.item(QString("launcher.") + id + ".name"); return n && n->isVisible(); };
    const auto near = [](int a, int b) { return std::abs(a - b) <= 1; };  // of places rounded to whole pixels
    const auto told = [&] {  // which node the page that is shown is told
        auto* full = host.full();
        auto* model = full ? full->property("model").value<QObject*>() : nullptr;
        return model ? model->property("view").toString() : QString("none");
    };
    const auto opens = [&](const char* presentation, const char* view) {
        const bool ok = wait([&] { return host.active() == presentation && host.view(QString(presentation).section('.', 0, 0)) == view && told() == view; });
        if (!ok) qCritical() << host.active() << host.views() << told();
        return ok;
    };

    // What the System UI reads of the manifests: the tree's nodes depth first, by their paths, the other's page last under the root.
    const auto& apps = shell.features.snapshot();
    const auto* agenda = apps.find("test-music");
    const auto* cabin = apps.find("test-navigation");
    CHECK(agenda && cabin && apps.find("test-plain") && apps.find("test-radio")->views.isEmpty());
    QStringList names;
    for (const auto& v : agenda->views) names << v.view + ":" + v.parent + ":" + v.presentation + (v.items ? ":items" : "");
    CHECK(names == QStringList({"calendar::test-music.full:items", "calendar/day:calendar:test-music.full", "calendar/week:calendar:test-music.full",
                                "calendar/month:calendar:test-music.full", "todo::test-music.full", "notes::test-music.full", "::test-plain.full"}));
    CHECK(agenda->defaultView.isEmpty() && cabin->defaultView == "seats" && cabin->views.size() == 7 && apps.find("test-plain")->viewOf == "test-music");
    CHECK(cabin->opening("charging") == "charging/limit" && cabin->opening("") == "seats" && cabin->opening("seats") == "seats" && cabin->opening("garage") == "seats");
    CHECK(wait([&] { return host.card("test-music") && host.card("test-radio"); }) && !host.card("test-plain") && !host.card("test-navigation"));
    CHECK(tab("test-plain") && !tab("test-plain")->isVisible() && tab("test-navigation")->isVisible());
    {   // a view begun by day: its model, its scheme and the catalog's Look in its engine say so, and follow
        auto* card = host.card("test-music");
        auto* model = card->property("model").value<QObject*>();
        auto* look = qmlEngine(card) ? qmlEngine(card)->singletonInstance<QObject*>("IVX.Catalog", "Look") : nullptr;
        const auto scheme = [&](const char* role) { return model->property("scheme").toMap()[role].value<QColor>(); };
        CHECK(model && look && model->property("mode") == "day" && look->property("mode") == "day");
        CHECK(scheme("bg") == QColor("#fdf6e3") && scheme("text") == QColor("#073642") && scheme("accent") == QColor("#cb4b16"));
        CHECK(model->property("scheme").toMap().size() == 20);  // the roles of ivx.js and the mode
        CHECK(shell.appearance.choose("auto") && model->property("mode") == "night" && look->property("mode") == "night");
        CHECK(scheme("bg") == QColor("#002b36") && scheme("text") == QColor("#93a1a1") && model->property("scheme").toMap()["mode"] == "night");
    }
    std::puts("PASS MB-01 a tree's nodes depth first by their paths, another plugin's page last; each view is given the colour scheme, and a change of it");

    // Nina small, as the bar is drawn for (1280 wide, IVX-HMI-BAR §2): beside her panel the row scrolls to what is pressed.
    host.minimize();
    CHECK(wait([&] { return !host.projection().appliedPersona && rect("topBar").width() == 1280; }));
    for (const char* id : {"test-radio", "test-music", "test-navigation"}) CHECK(!expanded(id) && !shell.item(QString("launcher.") + id + ".views")->isVisible() && named(id));
    const auto radio = rect("launcher.test-radio"), music = rect("launcher.test-music");
    CHECK(music.width() == rect("launcher.test-music.self").width() + 8 && music.height() == 42);
    shot("menus-closed");

    // Agenda pressed: its own page, lit as one of the buttons, and its first level; the others show their icons alone.
    CHECK(click("launcher.test-music") && opens("test-music.full", "") && expanded("test-music") && settled("test-music"));
    CHECK(rect("launcher.test-music").x() < music.x() || near(rect("launcher.test-music").x(), music.x()));
    CHECK(!named("test-radio") && !named("home") && !named("settings") && !named("test-navigation") && named("test-music"));
    CHECK(rect("launcher.test-radio").width() < radio.width() && rect("launcher.test-radio").height() == 42);
    for (const char* node : {"calendar", "todo", "notes", "timers"}) CHECK(seen(QString("test-music.") + node) && !lit(QString("test-music.") + node));
    CHECK(!seen("test-music.day") && !seen("test-music.crumb.calendar") && lit("test-music.self"));
    CHECK(tab("test-music")->property("color").value<QColor>() == QColor("#24cb4b16"));  // a faint fill, not the accent
    shot("menus-agenda");
    std::puts("PASS MB-02 a launcher with a menu widens into its first level; Agenda opens its own page, lit; the others show their icons alone");

    // Down the tree: Calendar, a page with nodes under it: its page, its nodes after it as a breadcrumb; a node of it; the crumb
    // back; the root back to the root; the root again changes nothing: its page is up, so its button is lit and its menu open.
    CHECK(click("launcher.test-music.calendar") && opens("test-music.full", "calendar") && settled("test-music"));
    CHECK(lit("test-music.crumb.calendar") && !lit("test-music.self") && seen("test-music.day") && seen("test-music.week") && !seen("test-music.todo"));
    shot("menus-agenda-calendar");
    CHECK(click("launcher.test-music.week") && opens("test-music.full", "calendar/week") && lit("test-music.week") && !lit("test-music.crumb.calendar"));
    CHECK(seen("test-music.crumb.calendar") && seen("test-music.day"));     // a node without nodes keeps its level
    shot("menus-agenda-week");
    CHECK(click("launcher.test-music.crumb.calendar") && opens("test-music.full", "calendar") && lit("test-music.crumb.calendar") && !lit("test-music.week"));
    CHECK(click("launcher.test-music.week") && opens("test-music.full", "calendar/week"));
    CHECK(click("launcher.test-music.self") && opens("test-music.full", "") && lit("test-music.self") && seen("test-music.todo") && !seen("test-music.crumb.calendar"));
    CHECK(click("launcher.test-music.self") && !wait([&] { return !expanded("test-music") || !lit("test-music.self") || host.active() != "test-music.full"; }, 500));
    CHECK(settled("test-music") && seen("test-music.todo") && !named("test-radio"));
    shot("menus-agenda-again");
    CHECK(click("launcher.test-music.notes") && opens("test-music.full", "notes") && lit("test-music.notes") && !lit("test-music.self"));
    CHECK(click("launcher.test-music.self") && opens("test-music.full", "") && lit("test-music.self"));
    std::puts("PASS MB-03 down the tree with breadcrumbs and back by a crumb; the plugin's button goes back to the root, and at the root leaves it lit and open");

    // Another plugin's page as a node: Agenda's menu stays open with it lit.
    CHECK(click("launcher.test-music.timers") && opens("test-plain.full", "") && expanded("test-music") && lit("test-music.timers") && !lit("test-music.self"));
    CHECK(host.full() && host.full()->property("model").value<QObject*>() && settled("test-music"));
    shot("menus-agenda-timers");
    CHECK(click("launcher.test-music.self") && opens("test-music.full", "") && lit("test-music.self") && !lit("test-music.timers"));
    std::puts("PASS MB-04 a page that is a node of another's opens from its button, that menu open and it lit; Agenda's own again from it");

    // Cabin: no page of its own; a press opens its first node with one; Charging, without one either, opens its first; Agenda's folds.
    CHECK(click("launcher.test-navigation") && opens("test-navigation.full", "seats") && expanded("test-navigation") && !expanded("test-music"));
    CHECK(settled("test-music") && settled("test-navigation") && named("test-navigation") && !named("test-music"));
    CHECK(lit("test-navigation.seats") && !lit("test-navigation.self") && !lit("test-navigation.doors") && seen("test-navigation.charging") && !seen("test-navigation.driver"));
    shot("menus-cabin");
    CHECK(click("launcher.test-navigation.charging") && opens("test-navigation.full", "charging/limit") && settled("test-navigation"));
    CHECK(lit("test-navigation.limit") && seen("test-navigation.schedule") && seen("test-navigation.crumb.charging") && !lit("test-navigation.crumb.charging"));
    shot("menus-cabin-charging");
    CHECK(click("launcher.test-navigation.seats") == false);  // not on this level
    CHECK(click("launcher.test-navigation.self") && opens("test-navigation.full", "seats") && lit("test-navigation.seats") && seen("test-navigation.doors"));
    CHECK(click("launcher.test-navigation.self") && !wait([&] { return !expanded("test-navigation") || !lit("test-navigation.seats") || host.active() != "test-navigation.full"; }, 500));
    std::puts("PASS MB-05 a plugin without a page opens its first node with one, and so does a node without one; the other menu folds");

    // Another launcher, Home or Settings folds the menu; the plain launcher is as it was, its own way of being lit too.
    CHECK(click("launcher.test-radio") && wait([&] { return host.active() == "test-radio.full"; }) && !expanded("test-navigation") && settled("test-navigation"));
    CHECK(rect("launcher.test-radio") == radio && lit("test-radio") && !lit("test-radio.self") && named("test-navigation"));
    CHECK(tab("test-radio")->property("views").toList().isEmpty() && !shell.item("launcher.test-radio.views")->isVisible());
    CHECK(click("launcher.test-music") && opens("test-music.full", "") && click("launcher.home") && wait([&] { return host.mode() == "home"; }) && !expanded("test-music"));
    CHECK(click("launcher.test-music") && opens("test-music.full", "") && expanded("test-music") && click("launcher.settings") && wait([&] { return host.mode() == "settings"; }) && !expanded("test-music"));
    CHECK(click("launcher.settings.self") && !wait([&] { return !expanded("settings") || host.mode() != "settings"; }, 500));
    CHECK(expanded("settings") && settled("test-music") && !named("test-music"));  // the settings have a menu too: the others show their icons alone
    CHECK(click("launcher.home") && wait([&] { return host.mode() == "home"; }) && settled("settings") && wait([&] { return rect("launcher.test-music") == music; }));
    std::puts("PASS MB-06 another launcher, Home or Settings folds the menu; a launcher without a menu is unchanged");

    // The widening moves, 0.28 s; with reduced motion asked for it is there at once.
    QList<int> widths;
    const auto noted = QObject::connect(tab("test-music"), &QQuickItem::widthChanged, [&] { widths << qRound(tab("test-music")->width()); });
    CHECK(click("launcher.test-music") && opens("test-music.full", "") && settled("test-music"));
    const int open = qRound(tab("test-music")->width());
    CHECK(widths.size() > 3 && near(widths.last(), open));
    CHECK(click("launcher.home") && wait([&] { return host.mode() == "home"; }) && settled("test-music"));
    shell.item("topBar")->setProperty("reducedMotion", true);
    widths.clear();
    CHECK(click("launcher.test-music") && wait([&] { return expanded("test-music"); }));
    CHECK(widths.size() == 1 && near(widths.first(), open) && opens("test-music.full", ""));
    QObject::disconnect(noted);
    shell.item("topBar")->setProperty("reducedMotion", false);
    std::puts("PASS MB-07 the ellipse widens in steps; with reduced motion asked for, at once");

    // Nina's word for the screen: a node by its own name opens as its button would, the bar along its path.
    const auto ask = [&](const char* word) {
        std::optional<Outcome> got;
        shell.core.screenAsked({ivx::Screen::Wish::Show, word}, [&](Outcome outcome, const ivx::Screen&) { got = outcome; });
        wait([&] { return got.has_value(); });
        return got.value_or(Outcome::NotSeen);
    };
    CHECK(ask("the calendar") == Outcome::Done && opens("test-music.full", "calendar") && lit("test-music.crumb.calendar") && expanded("test-music"));
    CHECK(ask("the week") == Outcome::Done && opens("test-music.full", "calendar/week") && lit("test-music.week") && seen("test-music.crumb.calendar"));
    CHECK(ask("the To-do") == Outcome::Done && opens("test-music.full", "todo") && lit("test-music.todo") && !seen("test-music.crumb.calendar"));
    CHECK(ask("seats") == Outcome::Done && opens("test-navigation.full", "seats") && expanded("test-navigation") && !expanded("test-music"));
    CHECK(ask("the driver") == Outcome::Done);
    CHECK(opens("test-navigation.full", "seats/driver"));
    CHECK(wait([&] { return lit("test-navigation.driver"); }, 1000));  // its level is drawn anew as it opens
    CHECK(seen("test-navigation.crumb.seats"));
    CHECK(ask("charging") == Outcome::Done && opens("test-navigation.full", "charging/limit") && lit("test-navigation.limit"));
    CHECK(ask("cabin") == Outcome::Done && opens("test-navigation.full", "seats"));  // its name: as its launcher
    CHECK(ask("timers") == Outcome::Done && opens("test-plain.full", "") && expanded("test-music") && lit("test-music.timers") && !expanded("test-navigation"));
    CHECK(ask("agenda") == Outcome::Done && opens("test-music.full", "") && lit("test-music.self"));
    CHECK(ask("the garage") == Outcome::NoSuchApp && host.active() == "test-music.full");
    bool timers = false;
    for (const auto& one : said->stands.apps) timers |= one.id == "test-plain" && one.name == "Timers";
    CHECK(timers);  // she is told of it as before
    std::puts("PASS MB-08 Nina names a node, \"the week\", \"the driver\", \"timers\": it opens as by its buttons, the menu along its path");

    // With Nina small the bar is 1280 wide: a menu open at its deepest fits beside the clock and her orb, the others icons alone.
    for (const char* id : {"test-music", "test-navigation"}) {
        CHECK(click("launcher.home") && wait([&] { return host.mode() == "home" && !expanded("test-music") && !expanded("test-navigation"); }));
        CHECK(click(QString("launcher.") + id) && wait([&] { return expanded(id); }) && settled(id));
        CHECK(click(QString("launcher.") + id + (QString(id) == "test-music" ? ".calendar" : ".seats")) && settled(id));
        CHECK(rect("launchers").contains(rect(QString("launcher.") + id)) && rect("launchers").contains(rect("launcher.settings")));
        CHECK(rect("orb").x() > rect("launchers").right() && rect("clock").x() > rect("orb").right() && rect("clock").right() <= 1280);
    }
    shot("menus-cabin-wide");
    std::puts("PASS MB-09 the bar fits 1280 with a menu open a level down, beside the clock and Nina's orb");
    // And in the three quarters beside her panel: each menu, a level down too, whole beside the clock, nothing scrolled.
    host.restore();
    CHECK(wait([&] { return host.projection().appliedPersona && rect("topBar").width() == 960; }));
    const auto whole = [&](const char* id) {
        return settled(id) && wait([&] { return rect("launchers").contains(rect(QString("launcher.") + id)) && rect("launchers").contains(rect("launcher.settings")); }) &&
               rect("launcher.home").right() <= rect("launchers").x() && rect("clock").x() > rect("launchers").right() && rect("clock").right() <= 960;
    };
    for (const char* id : {"test-music", "test-navigation"}) {
        CHECK(click("launcher.home") && wait([&] { return host.mode() == "home" && !expanded("test-music") && !expanded("test-navigation"); }));
        CHECK(click(QString("launcher.") + id) && wait([&] { return expanded(id); }) && whole(id));
        shot(QString(id) == "test-music" ? "menus-agenda-beside" : "menus-cabin-beside");
        CHECK(click(QString("launcher.") + id + (QString(id) == "test-music" ? ".calendar" : ".seats")) && whole(id));
        shot(QString(id) == "test-music" ? "menus-calendar-beside" : "menus-seats-beside");
    }
    host.settings();
    CHECK(wait([&] { return host.mode() == "settings" && expanded("settings"); }) && whole("settings"));
    shot("menus-settings-beside");
    CHECK(click("launcher.test-navigation") && opens("test-navigation.full", "seats"));
    host.minimize();
    CHECK(wait([&] { return !host.projection().appliedPersona && rect("topBar").width() == 1280; }));
    std::puts("PASS MB-12 beside Nina's panel each menu is whole in the 960 there are, a level down too");

    // A page asks for a node of its own menu (model.askView), as Cabin does when its doors open by Nina's word: the page and the
    // menu move together. Not a node of its tree, nor while it is not up: nothing changes.
    const auto askView = [&](const char* view) {
        auto* full = host.full();
        auto* model = full ? full->property("model").value<QObject*>() : nullptr;
        return model && QMetaObject::invokeMethod(model, "askView", Q_ARG(QString, QString(view)));
    };
    CHECK(ask("seats") == Outcome::Done && opens("test-navigation.full", "seats"));
    CHECK(askView("doors") && opens("test-navigation.full", "doors") && wait([&] { return lit("test-navigation.doors"); }, 1000));
    CHECK(askView("charging") && opens("test-navigation.full", "charging/limit") && wait([&] { return lit("test-navigation.limit"); }, 1000));
    CHECK(askView("seats/passenger") && opens("test-navigation.full", "seats/passenger"));
    CHECK(askView("garage")); QTest::qWait(200);
    CHECK(opens("test-navigation.full", "seats/passenger"));  // not a node of its: as it was
    auto* left = host.full() ? host.full()->property("model").value<QObject*>() : nullptr;
    CHECK(click("launcher.home") && wait([&] { return host.mode() == "home"; }));
    CHECK(left && QMetaObject::invokeMethod(left, "askView", Q_ARG(QString, QString("doors"))));
    QTest::qWait(200);
    CHECK(host.mode() == "home");  // a page that is not up opens nothing by itself
    std::puts("PASS MB-10 a page asks for a node of its own menu: page and menu move together; not another's, not while it is not up");

    // The bar's Settings has the menu of the plugin whose page they are: Nina, Plugins, System (the owner, 29 December 2026).
    const auto group = [&](const char* view) {
        const bool ok = wait([&] {
            QObject* model = nullptr;
            ivx::ui::walk(shell.window->contentItem(), [&](QQuickItem* item) {
                if (item->property("plugin") == "test-settings" && item->property("model").isValid()) model = item->property("model").value<QObject*>();
            });
            left = model;
            return host.mode() == "settings" && host.view("test-settings") == view && model && model->property("view") == view;
        });
        if (!ok) qCritical() << host.mode() << host.views() << left;
        return ok;
    };
    CHECK(!seen("test-settings"));
    CHECK(click("launcher.settings") && group("nina") && expanded("settings") && settled("settings") && lit("settings.nina"));
    CHECK(rect("launchers").contains(rect("launcher.settings")) && seen("settings.plugins") && seen("settings.system"));
    shot("menus-settings");
    CHECK(click("launcher.settings.system") && group("system") && wait([&] { return lit("settings.system"); }) && !lit("settings.nina"));
    CHECK(click("launcher.settings.plugins") && group("plugins"));
    CHECK(QMetaObject::invokeMethod(left, "askView", Q_ARG(QString, QString("nina"))) && group("nina"));  // Configure of a card in another group
    CHECK(ask("system") == Outcome::Done && group("system"));
    CHECK(click("launcher.home") && wait([&] { return host.mode() == "home" && !expanded("settings"); }));
    CHECK(ask("settings") == Outcome::Done && group("system"));  // by their name, as they were left
    CHECK(click("launcher.test-radio") && wait([&] { return host.active() == "test-radio.full"; }) && !expanded("settings"));
    CHECK(click("launcher.settings") && group("nina"));
    std::puts("PASS MB-11 the bar's Settings opens as a menu, Nina first; a group's button, the page and Nina's word lead to each");

    // A plugin whose own settings are a node of its menu (view.configure): the settings page is told the node's name, and asks for it to be
    // opened. The way back is the bar's Settings, which says so, and leads to the group that was left; so does closing the page.
    const auto asks = [&](const QVariantMap& what) {
        std::optional<QVariantMap> got;
        shell.core.settingsOf(what, [&](bool came, const QVariantMap& reply) { if (came) got = reply; });
        return got.value_or(QVariantMap());
    };
    auto* bar = tab("settings");
    CHECK(asks({{"name", "test-navigation"}})["panel"].toMap()["name"] == "Schedule" && asks({{"name", "test-navigation"}})["settings"].toMap().isEmpty());
    const auto car = shell.core.carPlugins();
    CHECK(std::any_of(car.begin(), car.end(), [](const auto& p) { return p.name == "test-navigation" && p.settings; }));
    CHECK(asks({{"name", "test-music"}}).isEmpty() && asks({{"name", "test-music"}, {"open", true}})["done"] == false);
    for (const bool closed : {false, true}) {
        CHECK(click("launcher.settings.plugins") && group("plugins") && bar->property("icon") == "settings");
        CHECK(asks({{"name", "test-navigation"}, {"open", true}})["done"] == true && opens("test-navigation.full", "charging/schedule"));
        CHECK(wait([&] { return bar->property("icon") == "back" && named("settings") && lit("test-navigation.schedule"); }));
        if (!closed) shot("menus-settings-back");
        if (closed) host.close({}, "card"); else CHECK(click("launcher.settings"));
        CHECK(group("plugins") && wait([&] { return bar->property("icon") == "settings"; }));
    }
    // Elsewhere meanwhile, the bar's Settings is as ever: its first group.
    CHECK(asks({{"name", "test-navigation"}, {"open", true}})["done"] == true && opens("test-navigation.full", "charging/schedule"));
    CHECK(click("launcher.home") && wait([&] { return host.mode() == "home" && bar->property("icon") == "settings"; }) && click("launcher.settings") && group("nina"));
    std::puts("PASS MB-15 a plugin's settings that are a node of its menu: opened from the settings, and the bar's Settings or its cross lead back to where they were");
    // What follows a deed of hers: her core says whose it was, and the page comes up at the node that fits, whatever was there.
    // One line of the log for each, also for one that is held back. The words were said `spoken` ms ago.
    const auto deed = [&](const char* app, const char* view, quint32 spoken, Outcome want, const char* line) {
        std::optional<Outcome> got;
        attentions.clear();
        shell.core.screenAsked({ivx::Screen::Wish::Attend, app, view, "a_deed", spoken}, [&](Outcome outcome, const ivx::Screen&) { got = outcome; });
        wait([&] { return got.has_value(); });
        const bool ok = got == want && attentions == QStringList(line);
        if (!ok) qCritical() << "attention" << app << view << (got ? int(*got) : -1) << attentions << "not" << line;
        return ok;
    };
    const auto homeAgain = [&] { return click("launcher.home") && wait([&] { return host.mode() == "home"; }) && (QTest::qWait(300), true); };
    CHECK(homeAgain() && deed("test-navigation", "doors", 200, Outcome::Done, "test-navigation/doors, after a_deed"));
    CHECK(opens("test-navigation.full", "doors") && wait([&] { return lit("test-navigation.doors"); }, 1000));
    CHECK(deed("test-navigation", "seats/driver", 200, Outcome::Done, "test-navigation/seats/driver, after a_deed") && opens("test-navigation.full", "seats/driver"));
    CHECK(deed("test-navigation", "seats/driver", 200, Outcome::Done, "not test-navigation/seats/driver, after a_deed: it is there already"));
    CHECK(deed("test-navigation", "", 200, Outcome::Done, "not test-navigation, after a_deed: it is there already") && opens("test-navigation.full", "seats/driver"));
    CHECK(homeAgain() && deed("test-navigation", "garage", 200, Outcome::Done, "test-navigation, after a_deed") && opens("test-navigation.full", "seats"));  // no node of its: its page
    CHECK(homeAgain() && deed("test-radio", "", 0, Outcome::Done, "test-radio, after a_deed") && wait([&] { return host.active() == "test-radio.full"; }));
    host.settings();
    CHECK(wait([&] { return host.mode() == "settings"; }) && deed("test-navigation", "doors", 200, Outcome::Done, "test-navigation/doors, after a_deed") && opens("test-navigation.full", "doors"));
    CHECK(deed("test-nobody", "", 200, Outcome::NoSuchApp, "not test-nobody, after a_deed: it has no page") && opens("test-navigation.full", "doors"));
    // Two deeds of one turn: each comes up, the last one stays.
    CHECK(homeAgain() && deed("test-navigation", "doors", 200, Outcome::Done, "test-navigation/doors, after a_deed") && deed("test-music", "todo", 250, Outcome::Done, "test-music/todo, after a_deed"));
    CHECK(opens("test-music.full", "todo"));
    std::puts("PASS MB-13 a deed of hers brings the page of whose it is, at its node, from Home, another page or the settings; two in a turn: the last");
    // The person comes first.
    CHECK(click("launcher.home") && wait([&] { return host.mode() == "home"; }));
    CHECK(deed("test-navigation", "doors", 5000, Outcome::Stays, "not test-navigation/doors, after a_deed: the person touched the screen after they spoke") && host.mode() == "home");
    QTest::qWait(300);
    shell.screen.typing = [] { return true; };
    CHECK(deed("test-navigation", "doors", 100, Outcome::Stays, "not test-navigation/doors, after a_deed: the person types") && host.mode() == "home");
    shell.screen.typing = [] { return false; };
    shell.experience->call(true);
    CHECK(deed("test-navigation", "doors", 100, Outcome::Stays, "not test-navigation/doors, after a_deed: a call has the screen") && host.mode() == "home");
    shell.experience->call(false);
    // She was asked in the same words to show another: that stands. Asked to show the same one, it is there, and nothing is done twice.
    CHECK(ask("the to-do") == Outcome::Done && deed("test-navigation", "doors", 250, Outcome::Stays, "not test-navigation/doors, after a_deed: she was asked to show something else") && opens("test-music.full", "todo"));
    CHECK(ask("doors") == Outcome::Done && deed("test-navigation", "doors", 250, Outcome::Done, "not test-navigation/doors, after a_deed: it is there already"));
    CHECK(deed("test-navigation", "seats", 5, Outcome::Done, "test-navigation/seats, after a_deed") && ask("seats") == Outcome::Done && opens("test-navigation.full", "seats"));
    std::puts("PASS MB-14 it stays as it is after a touch that came after the words, while the person types, in a call, and when she was asked to show another");
    // Whatever is open is marked, and the mark is in sight, whole and clear of the fades at the row's edges, however little room the row
    // has and however it came to be open. The page is of a plugin that is laid now, the last node of a menu longer than its room.
    CHECK(plugin("test-wide", "TestWide.View", argv[6], "Routines", 60,
                 "  launcher: false\n  menu_of: {plugin: test-music, id: routines, name: Routines, icon: routines}\n", false));
    std::optional<QString> added;
    shell.core.add("test-wide", [&](const QString& reason) { added = reason; });
    CHECK(wait([&] { return added.has_value(); }) && *added == "");
    for (const auto& v : apps.find("test-music")->views) CHECK(v.items == (v.view == "calendar"));  // the two pages are side by side under the root
    const auto marked = [&](const QString& name) {
        const auto there = [&] {
            QRect room = rect("launchers");
            if (const auto fade = rect("launchers.left"); !fade.isEmpty()) room.setLeft(fade.right());
            if (const auto fade = rect("launchers.right"); !fade.isEmpty()) room.setRight(fade.left());
            return lit(name) && room.contains(rect("launcher." + name));
        };
        const bool ok = wait(there, 2000) && (QTest::qWait(400), there());  // and it stays there, when all has come to rest
        if (!ok) qCritical() << name << "lit" << lit(name) << "at" << rect("launcher." + name) << "of" << rect("launchers") << "fades" << rect("launchers.left") << rect("launchers.right");
        return ok;
    };
    const auto third = [&](bool nina, bool pane) {  // the middle beside Nina's panel, the left window, both or neither
        if (nina) host.restore(); else host.minimize();
        host.setPane(pane ? "test-radio" : "", pane ? ivx::ui::PaneSize::Container : ivx::ui::PaneSize::Folded);
        const int all = nina ? 960 : 1280;
        return wait([&] { return host.projection().appliedPersona == nina && rect("topBar").width() == (pane ? all / 2 : all); });
    };
    for (const char* mode : {"day", "night"}) {
        CHECK(shell.appearance.choose(QString(mode) == "day" ? "light" : "dark"));
        // By her word, from Home, in each layout.
        for (const bool nina : {false, true}) for (const bool pane : {false, true}) {
            CHECK(click("launcher.home") && wait([&] { return host.mode() == "home"; }) && third(nina, pane));
            CHECK(ask("routines") == Outcome::Done && opens("test-wide.full", "") && settled("test-music") && marked("test-music.routines"));
            QTest::qWait(700);  // the colours have come (Theme)
            shot(qPrintable(QString("menus-routines-%1-%2").arg(rect("topBar").width()).arg(mode)));
        }
        // The row is as wide from one page to the next: what is marked comes into sight all the same, both ways, and by a press.
        CHECK(ask("agenda") == Outcome::Done && opens("test-music.full", "") && marked("test-music.self"));
        CHECK(ask("timers") == Outcome::Done && opens("test-plain.full", "") && marked("test-music.timers"));
        CHECK(ask("routines") == Outcome::Done && opens("test-wide.full", "") && marked("test-music.routines"));
        CHECK(click("launcher.test-music.timers") && opens("test-plain.full", "") && marked("test-music.timers"));
        CHECK(ask("the month") == Outcome::Done && opens("test-music.full", "calendar/month") && marked("test-music.month"));
        CHECK(ask("system") == Outcome::Done && wait([&] { return host.mode() == "settings"; }) && marked("settings.system"));
        CHECK(ask("plugins") == Outcome::Done && marked("settings.plugins"));
        CHECK(third(true, false) && click("launcher.home") && ask("radio") == Outcome::Done && wait([&] { return host.active() == "test-radio.full"; }) && marked("test-radio"));
        // It is open when the room becomes less: her panel comes, and the left window.
        CHECK(third(false, false) && ask("routines") == Outcome::Done && opens("test-wide.full", "") && marked("test-music.routines"));
        CHECK(third(true, false) && marked("test-music.routines") && third(true, true) && marked("test-music.routines"));
    }
    // A person who looks along the row is left there, also when the row is measured anew (the clock); the next page brings it back.
    auto* row = shell.item("launchers");
    const auto scrolled = [&] { return row->property("contentX").toReal(); };
    const qreal pulled = scrolled();
    const auto grip = rect("launchers").center();
    QTest::mousePress(shell.window, Qt::LeftButton, {}, grip);
    for (int i = 1; i <= 10; ++i) QTest::mouseMove(shell.window, grip + QPoint(12 * i, 0), 20);
    QTest::qWait(200);
    QTest::mouseRelease(shell.window, Qt::LeftButton, {}, grip + QPoint(120, 0));
    CHECK(wait([&] { return !row->property("moving").toBool(); }) && scrolled() < pulled - 50 && host.active() == "test-wide.full");
    const qreal there = scrolled();
    shell.item("clock")->setProperty("text", "00:00 00");
    QTest::qWait(300);
    CHECK(near(qRound(scrolled()), qRound(there)) && lit("test-music.routines"));
    CHECK(ask("timers") == Outcome::Done && opens("test-plain.full", "") && marked("test-music.timers"));
    std::puts("PASS MB-16 what is open is marked and in sight, the last of a long menu too, by word and by press, in each layout, day and night; a person who scrolls is left alone");
    return 0;
}
