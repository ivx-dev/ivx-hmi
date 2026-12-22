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

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 6);
    const auto root = qEnvironmentVariable("TEST_TMPDIR") + "/plugins", run = qEnvironmentVariable("RUN");
    const auto out = qEnvironmentVariable("OUT");
    auto wait = [](auto condition, int ms = 4000) { return QTest::qWaitFor(condition, ms); };
    CHECK(install(root, "web-radio", argv[2], manifest("web-radio", "TestRadio.View").replace("order: 20", "order: 40")));

    ivx::ui::Shell shell;
    CHECK(shell.discover(argv[3], argv[4], QString(argv[5]) + "/manifest.json"));
    // The library says it is test-radio's: under another name it is refused, and the shell runs on.
    auto found = shell.core.discoverPlugins({root}, run, [] { return ivx::Platform{{"ivx-view/1"}, {}, {}}; });
    CHECK(found.size() == 1 && found[0].reason.contains("another plugin") && shell.core.ids() == QStringList{"radio"});
    CHECK(QDir(root + "/web-radio").removeRecursively());
    auto text = manifest("test-radio", "TestRadio.View").replace("order: 20", "order: 40").replace("region: media", "region: context");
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

    // Home: both cards, each in its region.
    CHECK(wait([&] { return shown(shell.host.card("test-radio")) == "up|stopped|1"; }));
    CHECK(shell.host.card("test-radio")->parentItem() == shell.item("slot.context.0"));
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

    // Gone from the device: refused at activation, in words, and only this one.
    CHECK(shell.core.setEnabled("test-radio", false) && wait([&] { return shell.core.state("test-radio") == State::Disabled; }));
    CHECK(wait([&] { return !shell.host.card("test-radio"); }) && shell.core.state("radio") == State::Active);
    CHECK(shell.core.setEnabled("test-radio", true));
    CHECK(wait([&] { return shown(shell.host.card("test-radio")) == "up|playing|1"; }));
    std::puts("PASS UI-PL-03 disabled and enabled again without a trace of the first time");
}
