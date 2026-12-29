// One plugin installed, exchanged for its next version, and taken out while the System UI runs (ivx-docs IVX-HMI-LIVE §7): nothing
// else on the screen is made anew, and nothing of the old version stays in the process.
#include "Shell.h"
#include "Nodes.h"
#include "Support.h"
#include <QGuiApplication>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <cstdio>
#include <optional>
#include <unistd.h>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

using Outcome = ivx::Screen::Outcome;

struct Said : Nodes {
    void plugins(const std::vector<ivx::CarPlugin>& now) override { all = now; }
    std::vector<ivx::CarPlugin> all;
    ivx::CarPlugin of(const QString& name) const {
        for (const auto& one : all) if (one.name == name) return one;
        return {};
    }
};

static bool mapped(const QByteArray& part) {
    QFile maps("/proc/self/maps");
    return maps.open(QIODevice::ReadOnly) && maps.readAll().contains(part);
}
static void maps() {  // what is mapped of the test's plugins, for a failure
    QFile file("/proc/self/maps");
    if (file.open(QIODevice::ReadOnly)) for (const auto& line : file.readAll().split('\n')) if (line.contains("/plugins/test-")) qInfo("%s", line.constData());
}
static long resident() {  // in pages
    QFile file("/proc/self/statm");
    return file.open(QIODevice::ReadOnly) ? file.readAll().split(' ').value(1).toLong() : 0;
}

int main(int argc, char** argv) {
    // Here each library has a libstdc++ of its own, and each of those keeps 72 KB for exceptions that it never gives back. On the car
    // they share one. Without this LIVE-06 would measure that and nothing else; read by each copy as it is loaded.
    ::setenv("GLIBCXX_TUNABLES", "glibcxx.eh_pool.obj_count=0", 1);
    QGuiApplication app(argc, argv);
    CHECK(argc == 8);
    const auto root = qEnvironmentVariable("TEST_TMPDIR") + "/plugins", off = qEnvironmentVariable("TEST_TMPDIR") + "/switched-off";
    auto wait = [](auto condition, int ms = 4000) { return QTest::qWaitFor(condition, ms); };
    const QByteArray Tree = "  menu:\n    items: [{id: near, name: Near}, {id: far, name: Far}]\n", Less = "  menu:\n    items: [{id: near, name: Near}, {id: new, name: New}]\n";
    // Laid as rpm does it: the version before is away when the next is there, and before IVI Core hears of it.
    const auto lay = [&](const QByteArray& version, const QByteArray& tree, const QByteArray& more = {}) {
        QDir(root + "/test-radio").removeRecursively();
        return install(root, "test-radio", version == "0.1.0" ? argv[1] : argv[2],
                       manifest("test-radio", "TestRadio.View", "id: 77\nversion: " + version + "\n" + more).replace("  presentations:", tree + "  presentations:"));
    };
    const auto music = manifest("test-music", "TestMusic.View", "id: 78\n").replace("Test radio", "Music").replace("order: 20", "order: 30")
                           .replace("  presentations:", "  menu:\n    items: [{id: songs, name: Songs}]\n  presentations:");
    const auto plain = manifest("test-plain", "TestPlain.View", "id: 79\n").replace("Test radio", "Timers").replace(", {id: card, kind: card}", "")
                           .replace("  presentations:", "  launcher: false\n  menu_of: {plugin: test-music, id: timers, name: Timers, icon: timer}\n  presentations:");
    CHECK(lay("0.1.0", Tree) && install(root, "test-music", argv[3], music));

    ivx::ui::Shell shell;
    auto nodes = std::make_unique<Said>();
    auto* said = nodes.get();
    shell.core.useNodes(std::move(nodes));
    CHECK(shell.discover(argv[5], argv[6], QString(argv[7]) + "/manifest.json"));
    for (const auto& read : shell.core.discoverPlugins({root}, [&] { return ivx::Platform{{"ivx-view/1"}, {}, {}, ivx::readSwitchedOff(off)}; })) CHECK(read.outcome == ivx::PluginRead::Loaded);
    said->start("test-radio", "a", 1, "on");
    said->start("test-music", "a", 1, "on");
    CHECK(shell.load() && QTest::qWaitForWindowExposed(shell.window));
    auto& host = shell.host;
    const auto shown = [](QQuickItem* item) { return item ? item->property("shown").toString() : QString("none"); };
    using Do = void (ivx::Registry::*)(const QString&, ivx::Registry::Changed);
    std::optional<QString> why;
    int answers = 0;
    const auto change = [&](Do what, const char* name) {  // the answer; "never" when none came
        why.reset();
        answers = 0;
        (shell.core.*what)(name, [&](const QString& reason) { why = reason; ++answers; });
        if (why) return QString("at once");
        const bool came = wait([&] { return why.has_value(); });
        QTest::qWait(60);  // and what it brings about
        return came && answers == 1 ? *why : QString("never");
    };
    const auto Replace = &ivx::Registry::replace, Add = &ivx::Registry::add, Out = &ivx::Registry::takeOut;
    const auto open = [&](const char* view) {
        host.select("test-radio.full", "launcher", view);
        return wait([&] { return host.active() == "test-radio.full" && host.view("test-radio") == view; });
    };
    CHECK(wait([&] { return host.card("test-radio") && host.card("test-music"); }));

    // LIVE-01
    CHECK(open("") && shown(host.full()) == "up|on|1" && mapped("/0.1.0/view.so"));
    const QPointer<QQuickItem> bar = shell.item("topBar"), launcher = shell.item("launcher.test-music"), own = shell.item("launcher.test-radio"),
                               nina = shell.item("persona"), card = host.card("test-music"), inside = card;
    CHECK(bar && launcher && own && nina && card);
    CHECK(lay("0.2.0", Tree) && change(Replace, "test-radio") == "");
    CHECK(wait([&] { return host.active() == "test-radio.full" && shown(host.full()) == "0.2.0 up|on|1"; }));
    if (mapped("/test-radio/view/x86_64/0.1.0/")) maps();
    CHECK(!mapped("/test-radio/view/x86_64/0.1.0/") && mapped("/0.2.0/view.so"));
    CHECK(bar == shell.item("topBar") && launcher == shell.item("launcher.test-music") && own == shell.item("launcher.test-radio") && nina == shell.item("persona"));
    CHECK(card && card == host.card("test-music") && said->of("test-radio").version == "0.2.0");
    std::puts("PASS LIVE-01 the next version is shown, nothing of the one before is mapped; the bar, the launchers, another's card and Nina are the same objects");

    // LIVE-02
    CHECK(open("near") && lay("0.1.0", Less) && change(Replace, "test-radio") == "");
    CHECK(wait([&] { return host.active() == "test-radio.full" && shown(host.full()) == "up|on|1"; }) && host.view("test-radio") == "near");
    CHECK(lay("0.2.0", Tree) && change(Replace, "test-radio") == "" && open("far") && lay("0.1.0", Less) && change(Replace, "test-radio") == "");
    CHECK(wait([&] { return host.active() == "test-radio.full"; }) && host.view("test-radio") == "");
    host.home();
    CHECK(wait([&] { return host.mode() == "home"; }) && lay("0.2.0", Tree) && change(Replace, "test-radio") == "" && host.mode() == "home");
    CHECK(wait([&] { return host.card("test-radio"); }));
    std::puts("PASS LIVE-02 it is open at the same view after; at its first page where the new menu lacks that; and one that was not open is not opened");

    // LIVE-03
    CHECK(change(Add, "test-plain").contains("no plugin of this name") && install(root, "test-plain", argv[4], plain) && change(Add, "test-plain") == "");
    const auto grafted = [&] { const auto* of = shell.features.snapshot().find("test-music"); return std::any_of(of->views.begin(), of->views.end(), [](const auto& v) { return v.id == "timers"; }); };
    CHECK(grafted() && launcher && launcher == shell.item("launcher.test-music") && card == host.card("test-music"));
    CHECK(change(Add, "test-plain") == "it is here already" && change(Out, "test-plain") == "" && !grafted());
    CHECK(change(Out, "test-radio") == "" && !shell.item("launcher.test-radio") && change(Add, "test-radio") == "" && shell.item("launcher.test-radio") && launcher);
    said->start("test-radio", "b", 1, "on");
    std::puts("PASS LIVE-03 one that is laid after the start: its launcher, and its node in another's menu; a second time it is refused");

    // LIVE-04
    CHECK(open("far") && change(Out, "test-radio") == "");
    CHECK(wait([&] { return host.mode() == "home"; }) && !shell.item("launcher.test-radio") && !host.card("test-radio") && !mapped("/test-radio/"));
    std::optional<Outcome> told;
    shell.core.screenAsked({ivx::Screen::Wish::Show, "Far"}, [&](Outcome outcome, const ivx::Screen&) { told = outcome; });
    CHECK(wait([&] { return told.has_value(); }) && *told == Outcome::NoSuchApp && said->of("test-radio").name.isEmpty());
    CHECK(change(Out, "test-radio").contains("no plugin of this name") && launcher && card == host.card("test-music"));
    std::puts("PASS LIVE-04 the open one is taken out: Home, no launcher, no word of it for Nina, its library is gone");

    // LIVE-05
    CHECK(change(Add, "test-radio") == "" && open("") && lay("0.1.0", Tree, "needs: [nothing/1]\n"));
    const auto refused = change(Replace, "test-radio");
    if (!refused.contains("nothing/1") || said->of("test-radio").why != refused) qInfo() << refused << said->of("test-radio").state << said->of("test-radio").why;
    CHECK(refused.contains("nothing/1") && said->of("test-radio").state == "refused" && said->of("test-radio").why == refused);
    CHECK(wait([&] { return host.mode() == "home"; }) && !shell.item("launcher.test-radio") && launcher && card == host.card("test-music"));
    CHECK(lay("0.1.0", Tree) && change(Replace, "test-radio") == "" && said->of("test-radio").state != "refused" && shell.item("launcher.test-radio"));
    std::puts("PASS LIVE-05 a version that is refused is on the Plugins card with the reason, nothing else changes, and the next one is taken");

    // Two at a time: the second is refused, and the first is answered.
    std::optional<QString> first, second;
    shell.core.replace("test-radio", [&](const QString& reason) { first = reason; });
    shell.core.replace("test-radio", [&](const QString& reason) { second = reason; });
    CHECK(wait([&] { return first && second; }) && *first == "" && second->contains("already"));

    // LIVE-06
    CHECK(open(""));
    long after = 0;
    for (int n = 1; n <= 100; ++n) {
        CHECK(lay(n % 2 ? "0.2.0" : "0.1.0", Tree) && change(Replace, "test-radio") == "");
        CHECK(wait([&] { return host.active() == "test-radio.full" && host.full(); }));
        if (n == 1) after = resident();
    }
    const long last = resident();
    std::printf("resident after the first %ld KiB, after the hundredth %ld KiB\n", after * ::sysconf(_SC_PAGESIZE) / 1024, last * ::sysconf(_SC_PAGESIZE) / 1024);
    CHECK(last <= after * 105 / 100 && launcher && card == host.card("test-music") && !mapped("/test-radio/view/x86_64/0.2.0/"));
    std::puts("PASS LIVE-06 a hundred in a row: its memory is within 5% of that after the first");

    // LIVE-07
    CHECK(wait([&] { return shell.core.state("radio") == ivx::Registry::State::Active; }) && mapped("libradio-app.so"));
    CHECK(shell.core.setEnabled("radio", false) && wait([&] { return shell.core.state("radio") == ivx::Registry::State::Disabled; }) && !mapped("libradio-app.so"));
    std::puts("PASS LIVE-07 a feature's library is not mapped after its release");

    // LIVE-09: switched off, as the updater does it: first its file says so, then the word that it is another now.
    const auto say = [&](const QByteArray& names) { QFile file(off); return file.open(QIODevice::WriteOnly) && file.write(names) == names.size(); };
    CHECK(lay("0.1.0", Tree) && change(Replace, "test-radio") == "" && open("far"));
    CHECK(say("no name\ntest-radio\n../x\n") && change(Replace, "test-radio") == "" && wait([&] { return host.mode() == "home"; }));
    CHECK(!shell.item("launcher.test-radio") && !host.card("test-radio") && !shell.core.isPlugin("test-radio") && !mapped("/test-radio/") && launcher && card == host.card("test-music"));
    const auto isOff = [&](const char* version) { const auto p = said->of("test-radio"); return p.name == "test-radio" && p.version == version && p.state == "off" && !p.process && !p.settings && p.removable; };
    CHECK(isOff("0.1.0"));
    CHECK(lay("0.2.0", Tree) && change(Replace, "test-radio") == "" && isOff("0.2.0") && !shell.core.isPlugin("test-radio") && !mapped("/test-radio/"));  // its next version is laid
    CHECK(change(Add, "test-radio") == "" && isOff("0.2.0"));
    CHECK(say("") && change(Replace, "test-radio") == "" && host.mode() == "home" && open("") && said->of("test-radio").state != "off" && shell.item("launcher.test-radio") && launcher);
    CHECK(say("test-radio\n") && change(Replace, "test-radio") == "" && isOff("0.2.0") && change(Out, "test-radio") == "" && said->of("test-radio").name.isEmpty());  // off, and then removed
    CHECK(lay("0.2.0", Tree, "preinstalled: true\nremovable: false\n") && change(Add, "test-radio") == "" && shell.core.isPlugin("test-radio") && said->of("test-radio").state != "off");
    CHECK(QFile::remove(off) && change(Out, "test-radio") == "" && lay("0.2.0", Tree, "needs: [nothing/1]\n") && change(Add, "test-radio").contains("nothing/1"));
    CHECK(say("test-radio\n") && change(Replace, "test-radio") == "" && isOff("0.2.0") && QFile::remove(off));  // one that was refused
    CHECK(change(Replace, "test-radio").contains("nothing/1") && said->of("test-radio").state == "refused" && change(Out, "test-radio") == "");
    {   // as the System UI starts: it is read so
        CHECK(lay("0.2.0", Tree) && say("test-radio\n"));
        ivx::Registry fresh;
        auto own = std::make_unique<Said>();
        const auto* list = own.get();
        fresh.useNodes(std::move(own));
        for (const auto& read : fresh.discoverPlugins({root}, [&] { return ivx::Platform{{"ivx-view/1"}, {}, {}, ivx::readSwitchedOff(off)}; }))
            CHECK((read.outcome == ivx::PluginRead::Loaded) == (read.name != "test-radio"));
        CHECK(wait([&] { return list->of("test-radio").state == "off"; }) && !fresh.isPlugin("test-radio") && fresh.isPlugin("test-music"));
        CHECK(QFile::remove(off));
    }
    std::puts("PASS LIVE-09 switched off it is in the list and nowhere else, its next version too; switched on it is back; what belongs to the car stays on");

    // LIVE-08
    if (!said->of("test-radio").name.isEmpty()) CHECK(change(Out, "test-radio") == "");
    CHECK(lay("0.2.0", Tree + "  restart: true\n") && change(Add, "test-radio") == "" && open("far"));
    for (const auto what : {Replace, Out}) CHECK(change(what, "test-radio").contains("view.restart"));
    CHECK(host.active() == "test-radio.full" && host.view("test-radio") == "far" && shell.item("launcher.test-radio") && mapped("/test-radio/"));
    std::puts("PASS LIVE-08 one that keeps a library is neither exchanged nor let go, and stands as it was");
    return 0;
}
