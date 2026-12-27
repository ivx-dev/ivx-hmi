// Plugins in Core (IVX-HMI §19): discovery, the view's library, activation and leaving, with the tests' own node in
// Theia's place (Nodes.h): it loads the view, and the test tells what the plugin would.
#include "Nodes.h"
#include "Registry.h"
#include "Support.h"
#include <QGuiApplication>
#include <QQuickItem>
#include <cstdio>

using State = ivx::Registry::State;
using Outcome = ivx::PluginRead::Outcome;

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 4);  // the three views
    const auto root = qEnvironmentVariable("TEST_TMPDIR") + "/plugins";
    const QString view = argv[1], broken = argv[2], future = argv[3];
    auto wait = [](auto condition, int ms = 3000) { return QTest::qWaitFor(condition, ms); };

    // PL-01: discovery. One good plugin among those with one thing wrong each.
    CHECK(install(root, "test-radio", view, manifest("test-radio", "TestRadio.View", "needs: [ivx-view/1]\n"
        "system: {services: [{name: mpd, provided_by: image, audio: {role: Music}}]}\n")));
    CHECK(install(root, "broken", broken, manifest("broken", "Broken.View")));
    CHECK(install(root, "future", future, manifest("future", "Future.View")));
    CHECK(install(root, "borrowed", view, manifest("borrowed", "Borrowed.View")));
    CHECK(install(root, "samemodule", view, manifest("samemodule", "Broken.View")));
    CHECK(install(root, "needy", view, manifest("needy", "Needy.View", "needs: [audio-focus/1]\n")));
    CHECK(install(root, "elsewhere", view, manifest("elsewhere", "Else.View").replace("[ivx]", "[host]")));
    CHECK(write(root + "/empty/readme", "no manifest"));
    const auto radioId = QByteArray::number(ivx::readPlugin(root + "/test-radio").manifest.id);
    CHECK(install(root, "twin", view, manifest("twin", "Twin.View", "id: " + radioId + "\n")));  // one address, one node
    CHECK(install(root, "old", view, manifest("old", "Old.View") + "module: {routes: [/ui/state]}\n"));
    ivx::Platform platform;
    platform.facilities = {"ivx-view/1"};
    platform.services["mpd"] = {"mpd.service", "unix:///run/mpd/socket", {"Music"}};
    {   // Without IVI Core's node a plugin with a view has nothing to load it.
        ivx::Registry none;
        QMap<QString, QString> said;
        for (const auto& f : none.discoverPlugins({root}, [&] { return platform; })) said[f.name] = f.reason;
        CHECK(none.ids().isEmpty() && said["test-radio"] == "this build has no node of IVI Core's");
    }
    ivx::Registry core;
    auto made = std::make_unique<Nodes>();
    auto* nodes = made.get();
    core.useNodes(std::move(made));
    int changes = 0;
    QObject::connect(&core, &ivx::Registry::changed, [&] { ++changes; });
    QMap<QString, ivx::Registry::Found> found;
    for (const auto& f : core.discoverPlugins({root}, [&] { return platform; })) {
        std::printf("  %s: %s %s\n", qPrintable(f.name),
                    f.outcome == Outcome::Loaded ? "loaded" : f.outcome == Outcome::Skipped ? "skipped" : "refused",
                    qPrintable(f.reason));
        found[f.name] = f;
    }
    CHECK(found.size() == 10 && (core.ids() == QStringList{"broken", "test-radio"}));
    CHECK(found["twin"].reason == "id " + radioId + " is already test-radio's" && found["old"].reason.contains("module: that form is gone"));
    CHECK(found["test-radio"].outcome == Outcome::Loaded && found["elsewhere"].outcome == Outcome::Skipped);
    CHECK(found["future"].reason.contains("org.ivx.hmi.View/1") && found["borrowed"].reason.contains("another plugin"));
    CHECK(found["samemodule"].reason.contains("Broken.View is taken") && found["needy"].reason.contains("audio-focus/1"));
    CHECK(found["empty"].outcome == Outcome::Refused);
    CHECK(core.isPlugin("test-radio") && !core.isPlugin("nothing") && core.state("test-radio") == State::Registered);
    CHECK(core.manifest("test-radio")["ui"].toObject()["name"] == "Test radio");
    for (const auto& f : core.discoverPlugins({root}, [&] { return platform; })) CHECK(f.outcome != Outcome::Loaded);
    {
        // Two roots: what the image has stays the image's, though its own is refused.
        const auto added = root + "-installed";
        CHECK(install(added, "borrowed", view, manifest("borrowed", "Other.View")));
        CHECK(install(added, "test-radio", view, manifest("test-radio", "TestRadio.View")));
        ivx::Registry two;
        two.useNodes(std::make_unique<Nodes>());
        QMap<QString, QString> last;
        for (const auto& f : two.discoverPlugins({root + "/none", added}, [&] { return platform; })) last[f.name] = f.reason;
        CHECK(two.ids() == QStringList{"test-radio"} && last["test-radio"].isEmpty());
        ivx::Registry both;
        both.useNodes(std::make_unique<Nodes>());
        for (const auto& f : both.discoverPlugins({root, added}, [&] { return platform; })) last[f.name] = f.reason;
        CHECK(last["borrowed"] == ivx::Shadowed && last["test-radio"] == ivx::Shadowed && both.ids() == core.ids());
    }
    std::puts("PASS PL-01 discovery: one bad plugin does not hold back another");

    // PL-02: activation. Checked again against the device as it is now; a view that
    // does not load fails its plugin alone.
    platform.services.clear();
    CHECK(!core.initialize("test-radio") && wait([&] { return core.state("test-radio") == State::Failed; }));
    CHECK(core.error("test-radio").contains("mpd is not on this device"));
    platform.services["mpd"] = {"mpd.service", "unix:///run/mpd/socket", {"Music"}};
    CHECK(core.initialize("broken") && wait([&] { return core.state("broken") == State::Failed; }));
    if (!core.error("broken").contains("IvxMissing")) qCritical() << core.error("broken");
    CHECK(core.error("broken").contains("IvxMissing"));
    CHECK(!core.initialize("test-radio", {}, nullptr));  // the fixture's way in is not a plugin's
    CHECK(core.initialize("test-radio") && wait([&] { return core.state("test-radio") == State::Ready; }));
    std::puts("PASS PL-02 activation: a system part gone since discovery, a broken view");

    // PL-03: what its node tells is shown, marked when it may be old; a call; leaving, and a new activation that reads it again.
    QPointer<QQuickItem> panel = core.present("test-radio", "full");
    CHECK(panel);
    auto shown = [&] { return panel ? panel->property("shown").toString() : QString("gone"); };
    auto shows = [&](const char* text, int ms = 3000) {
        if (wait([&] { return shown() == text; }, ms)) return true;
        qCritical() << "shown" << shown() << "expected" << text;
        return false;
    };
    CHECK(shows("connecting|-|-") && !core.available("test-radio") && core.state("test-radio") == State::Active);
    nodes->start("test-radio", "a", 3, "playing");
    CHECK(shows("up|playing|3") && core.available("test-radio"));
    nodes->event("test-radio", 4, "stopped");
    CHECK(shows("up|stopped|4"));
    const auto send = [&](const char* operation, const QVariantMap& args = {}) {
        QVariant out;
        panel->setProperty("answers", 0);
        QMetaObject::invokeMethod(panel, "send", Q_RETURN_ARG(QVariant, out), Q_ARG(QVariant, operation), Q_ARG(QVariant, args));
        return out.toBool();
    };
    const auto answered = [&](const char* text) {
        if (wait([&] { return panel->property("answers").toInt() == 1 && panel->property("answered") == text; })) return true;
        qCritical() << "answered" << panel->property("answers") << panel->property("answered") << "expected" << text;
        return false;
    };
    nodes->plugins_["test-radio"].answer = {{"station", "one"}};
    CHECK(send("play", {{"station", "one"}}) && answered("true {\"station\":\"one\"}"));
    CHECK(nodes->calls == QStringList{"test-radio play {\"station\":\"one\"}"} && shown() == "up|stopped|4");  // an answer is not the state
    nodes->kill("test-radio");
    CHECK(shows("away|stopped|4") && !core.available("test-radio") && core.state("test-radio") == State::Active);
    CHECK(!send("play"));  // nobody there
    nodes->start("test-radio", "b", 1, "playing");
    CHECK(shows("up|playing|1"));
    CHECK(core.deactivate("test-radio") && wait([&] { return core.state("test-radio") == State::Registered; }) && !panel);
    CHECK(!nodes->plugins_["test-radio"].link);  // its view is unloaded
    nodes->event("test-radio", 2, "stopped");
    CHECK(core.initialize("test-radio") && wait([&] { return core.state("test-radio") == State::Ready; }));
    panel = core.present("test-radio", "full");
    CHECK(panel && shows("up|stopped|2"));  // read again, nothing of the first time
    CHECK(core.setEnabled("test-radio", false) && wait([&] { return core.state("test-radio") == State::Disabled; }));
    CHECK(!core.initialize("test-radio") && core.remove("test-radio") && core.remove("broken") && core.ids().isEmpty());
    CHECK(changes > 0);
    std::puts("PASS PL-03 what its node tells, and that it may be old; a call; leaving unloads the view, and a new activation reads the state again");
}
