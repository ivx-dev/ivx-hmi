// What comes and goes on the System UI (system-ui/README.md, "A page that comes by itself"), by touch, as a phone's own screen does by
// its cable: `beam` shows what is connected, and only while it is; `talk` is a plugin without a button in the bar whose own settings are
// a node of its menu; `radio` is a plain one.
//   visits_check TALK_VIEW BEAM_VIEW RADIO_VIEW SETTINGS_VIEW
#include "Nodes.h"
#include "Shell.h"
#include "Support.h"
#include <QGuiApplication>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <cstdio>
#include <optional>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

using Outcome = ivx::Screen::Outcome;

static QStringList visits;
static QtMessageHandler before;
static void hears(QtMsgType type, const QMessageLogContext& at, const QString& line) {
    if (line.startsWith("ivx-system-ui: visit: ")) visits << line.mid(22);
    before(type, at, line);
}

struct Said : Nodes {
    void screen(const ivx::Screen& now) override { stands = now; }
    // The plugin's node tells its whole state; a new start of its process attaches first.
    void tells(const QString& name, const QVariantMap& state, const QString& start = {}) {
        auto& p = plugins_[name];
        const bool fresh = !start.isEmpty();
        if (fresh) p.start = start, p.revision = 0, p.up = true;
        ++p.revision, p.state = state;
        if (fresh) attached(p.id, start, {});
        if (p.link && fresh) p.link->reached(true);
        if (p.link) p.link->told(p.start, p.revision, p.state, fresh);
    }
    ivx::Screen stands;  // as Nina is told
};

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    before = qInstallMessageHandler(hears);
    CHECK(argc == 5);
    const auto root = qEnvironmentVariable("TEST_TMPDIR") + "/plugins";
    auto wait = [](auto condition, int ms = 4000) { return QTest::qWaitFor(condition, ms); };
    const auto plugin = [&](const QByteArray& name, const QByteArray& module, const char* library, const QByteArray& title, const QByteArray& more) {
        return install(root, name, library, manifest(name, module).replace("Test radio", title).replace("  presentations:", more + "  presentations:"));
    };
    CHECK(plugin("test-music", "TestMusic.View", argv[1], "Talk",
                 "  launcher: false\n  configure: phones\n  menu: {items: [{id: phones, name: Phones, icon: phone}]}\n"));
    CHECK(plugin("test-navigation", "TestNavigation.View", argv[2], "Beam", "  launcher: false\n"));
    CHECK(plugin("test-radio", "TestRadio.View", argv[3], "Radio", ""));
    CHECK(install(root, "test-settings", argv[4], manifest("test-settings", "TestSettings.View").replace("Test radio", "Nina")
                      .replace("  presentations: [{id: full, kind: full}, {id: card, kind: card}]",
                               "  launcher: false\n  menu: {card: false, items: [{id: nina, name: Nina, icon: person}, {id: plugins, name: Plugins, icon: app}]}\n"
                               "  presentations: [{id: page, kind: settings}]")));
    const QString talk = "test-music", beam = "test-navigation", radio = "test-radio";

    ivx::ui::Shell shell;
    auto nodes = std::make_unique<Said>();
    auto* said = nodes.get();
    shell.core.useNodes(std::move(nodes));
    for (const auto& read : shell.core.discoverPlugins({root}, [] { return ivx::Platform{{"ivx-view/1"}, {}, {}}; })) {
        if (read.outcome != ivx::PluginRead::Loaded) qCritical() << read.reason;
        CHECK(read.outcome == ivx::PluginRead::Loaded);
    }
    uint64_t now = 1000000;  // L8's clock
    auto timed = std::make_unique<ivx::experience::Reference>([&now] { return now; });
    shell.host.rebind(*timed);
    shell.audio.setExperience(nullptr);
    shell.experience = std::move(timed);
    shell.audio.setExperience(shell.experience.get());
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
    const auto rests = [&](int ms = 1500) { QTest::qWait(ms); return true; };  // longer than the second in which it looks again
    const auto up = [&](const QString& name) { return wait([&] { return host.up() == name; }); };
    const auto home = [&] { host.home(); return up(""); };
    const auto stands = [&](const QString& name) { auto* card = host.card(name); return card && card->isVisible(); };
    const auto ask = [&](const char* word, ivx::Screen::Wish::What what = ivx::Screen::Wish::Show) {
        std::optional<Outcome> got;
        shell.core.screenAsked({what, word}, [&](Outcome outcome, const ivx::Screen&) { got = outcome; });
        wait([&] { return got.has_value(); });
        return got.value_or(Outcome::NotSeen);
    };
    const auto asks = [&](const QVariantMap& what) {
        std::optional<QVariantMap> got;
        shell.core.settingsOf(what, [&](bool came, const QVariantMap& reply) { if (came) got = reply; });
        wait([&] { return got.has_value(); }, 500);
        return got.value_or(QVariantMap());
    };
    const auto connected = [&](int visit) { said->tells(beam, {{"visit", visit}, {"state", visit ? "seen" : "none"}, {"headline", visit ? "" : "Plug in your phone"}}); };

    // Before its first word the card of one without a button is not there, not for a moment.
    CHECK(up("") && wait([&] { return stands(radio); }) && rests(300) && !host.card(beam) && !host.card(talk));
    said->tells(radio, {{"state", "on"}}, "r1");
    said->tells(talk, {{"state", "idle"}, {"headline", "secret"}}, "t1");
    said->tells(beam, {{"visit", 0}, {"headline", "Plug in your phone"}, {"active", false}}, "b1");
    CHECK(wait([&] { return stands(talk); }) && rests() && !host.card(beam) && host.up() == "");
    CHECK(rect("launcher.test-music").isEmpty() && rect("launcher.test-navigation").isEmpty() && !rect("launcher.test-radio").isEmpty());
    std::puts("PASS VI-01 neither has a button in the bar; a plugin's card is on Home, but that of what comes and goes only while it is there");

    // The page of one that has a menu for its settings, opened from its card: the bar stays as it is.
    const auto wide = rect("launcher.test-radio");
    host.select(talk + ".full", "card");
    CHECK(up(talk) && rests(500) && rect("launcher.test-radio") == wide && rect("launcher.test-music").isEmpty());
    CHECK(asks({{"name", talk}})["panel"].toMap()["name"] == "Phones" && !asks({{"name", talk}}).contains("state"));
    CHECK(asks({{"name", talk}, {"call", "more"}}).isEmpty() && !said->count(talk + " more"));  // nor may the settings call there
    CHECK(asks({{"name", beam}})["state"].toMap()["headline"] == "Plug in your phone");
    const auto car = shell.core.carPlugins();
    for (const auto& p : car)
        if (p.name == talk || p.name == beam || p.name == radio) CHECK(p.settings == (p.name != radio));
    host.settings();
    CHECK(up("settings") && asks({{"name", talk}, {"open", true}})["done"] == true && up(talk) && host.view(talk) == "phones");
    CHECK(rests(500) && rect("launcher.test-radio") == wide);
    CHECK(click("launcher.settings") && up("settings") && home());
    host.select(talk + ".full", "card");
    CHECK(up(talk) && host.view(talk).isEmpty() && home());  // from its card, its own page
    std::puts("PASS VI-02 its settings are opened from the settings and lead back; its page opened from its card does not narrow the bar; the settings read what the other says");

    // Nina's word.
    bool listed = false;
    for (const auto& one : said->stands.apps) listed |= one.id == beam;
    CHECK(listed && ask("beam") == Outcome::NothingThere && ask("test-navigation", ivx::Screen::Wish::Attend) == Outcome::NothingThere && host.up() == "" && host.mode() == "home");
    CHECK(ask("talk") == Outcome::Done && up(talk) && home());
    std::puts("PASS VI-03 Nina asked to open it while nobody is there: nothing is there, and no empty page; the other is opened");

    // Plugged in: up by itself, once; left, it stays away, whatever it tells; its card is the way back, the first on Home.
    host.select(radio + ".full");
    CHECK(up(radio));
    connected(1);
    CHECK(up(beam) && visits.filter("comes up").size() == 1);
    CHECK(home() && wait([&] { return stands(beam); }));
    CHECK(host.card(beam)->y() == 0 && host.card(beam)->width() == host.card(beam)->parentItem()->width() && host.card(radio)->y() > 0);
    // Under it the others keep their pairs: two to a row, as without it.
    CHECK(wait([&] { return host.card(radio)->y() == host.card(talk)->y() && host.card(radio)->x() != host.card(talk)->x() && host.card(radio)->y() > host.card(beam)->height(); }));
    connected(1);
    CHECK(rests() && host.up() == "");
    QMetaObject::invokeMethod(host.card(beam), "expand");
    CHECK(up(beam));
    host.select(radio + ".full");
    CHECK(up(radio));
    connected(1);
    CHECK(rests() && host.up() == radio && ask("beam") == Outcome::Done && up(beam));
    std::puts("PASS VI-04 it comes up once; left, it is not forced back, and its card or Nina's word leads to it");

    // Unplugged: what was there before, else Home; while it is not up nothing moves.
    connected(0);
    CHECK(up(radio) && rests() && host.up() == radio && !host.isOpen(beam));
    CHECK(home() && rests(300) && !stands(beam) && ask("beam") == Outcome::NothingThere);
    connected(2);
    CHECK(up(beam));  // plugged again
    connected(0);
    CHECK(up("") && rests() && host.up() == "");
    connected(3);
    CHECK(up(beam) && home() && wait([&] { return stands(beam); }));
    connected(0);
    CHECK(wait([&] { return !stands(beam); }) && host.up() == "" && !host.isOpen(beam));
    host.select(radio + ".full");
    CHECK(up(radio));
    connected(4);
    CHECK(up(beam));
    host.select(talk + ".full");
    CHECK(up(talk));
    connected(0);
    CHECK(rests() && host.up() == talk && home());
    std::puts("PASS VI-05 it goes with its cable: to what was up before, or Home; not up, nothing moves; plugged again it comes again");

    // What is above it: a call, the settings, the keyboard, a finger, a page that says it holds the screen. It waits, and comes.
    shell.experience->call(true);
    connected(5);
    CHECK(rests() && host.up() == "");
    shell.experience->call(false);
    CHECK(up(beam));
    shell.experience->call(true);  // a call during it changes nothing of it
    CHECK(rests() && host.up() == beam);
    shell.experience->call(false);
    connected(0);
    CHECK(up(""));
    host.settings();
    CHECK(up("settings"));
    connected(6);
    CHECK(rests() && host.up() == "settings");
    host.home();
    CHECK(up(beam));
    connected(0);
    CHECK(up(""));
    shell.visits.typing = [] { return true; };
    connected(7);
    CHECK(rests() && host.up() == "");
    shell.visits.typing = [] { return false; };
    CHECK(up(beam));
    connected(0);
    CHECK(up(""));
    const auto bare = rect("clock").center();
    QTest::mousePress(shell.window, Qt::LeftButton, {}, bare);
    connected(8);
    CHECK(rests() && host.up() == "");
    QTest::mouseRelease(shell.window, Qt::LeftButton, {}, bare);
    CHECK(up(beam));
    connected(0);
    CHECK(up(""));
    said->tells(talk, {{"holds", true}, {"active", true}});
    host.select(talk + ".full");
    CHECK(up(talk));
    connected(9);
    CHECK(rests() && host.up() == talk);
    said->tells(talk, {{"holds", false}, {"active", false}});
    CHECK(up(beam));
    connected(0);
    CHECK(up(""));  // what went on there has ended, and so it is no open page any more (L8's rule)
    // Gone again before it could come: nothing comes.
    host.settings();
    CHECK(up("settings"));
    connected(10);
    CHECK(rests(200));
    connected(0);
    CHECK(rests(200) && home() && rests() && host.up() == "");
    std::puts("PASS VI-06 it waits for a call, the settings, the keyboard, a finger and a page that holds the screen, and comes after them");

    // Seen and not touched it stays, past the three minutes after which L8 takes a page away; another's goes.
    host.select(radio + ".full");
    CHECK(up(radio));
    now += 200000;
    CHECK(up(""));
    connected(11);
    CHECK(up(beam));
    for (int i = 0; i < 4; ++i) { now += 60000; CHECK(rests(1200)); }
    CHECK(host.up() == beam);
    std::puts("PASS VI-07 it stays while it lasts, without a touch");

    // Its process ends and is there again: its page stays meanwhile, for nobody knows; then what the new one says.
    said->kill(beam);
    CHECK(rests() && host.up() == beam);
    said->tells(beam, {{"visit", 0}}, "b2");
    CHECK(up(""));
    connected(1);  // the new process counts from one: another visit all the same
    CHECK(up(beam));
    connected(2);  // the next was there before the last was seen to end: it is up already
    CHECK(rests() && host.up() == beam);
    host.select(radio + ".full");
    CHECK(up(radio));
    connected(3);
    CHECK(up(beam) && home());
    said->kill(beam);
    said->tells(beam, {{"visit", 3}}, "b3");  // the same number of another process: another visit
    CHECK(up(beam) && home());
    // Another L8: nothing comes again that has come.
    auto next = std::make_unique<ivx::experience::Reference>([&now] { return now; });
    host.rebind(*next);
    shell.audio.setExperience(nullptr);
    shell.experience = std::move(next);
    CHECK(up("") && rests() && host.up() == "");
    std::puts("PASS VI-08 a new process of its, and a new session of L8's: the visit is what counts");
    return 0;
}
