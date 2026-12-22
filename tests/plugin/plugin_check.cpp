// Installed plugins in Core (IVX-HMI §19): discovery, the view's library, and the
// link to the plugin host, against a fake host that is slow, wrong or gone.
#include "PluginModel.h"
#include "Registry.h"
#include "Support.h"
#include <QGuiApplication>
#include <QQuickItem>
#include <cstdio>

using State = ivx::Registry::State;
using Outcome = ivx::PluginRead::Outcome;

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 5);  // fake_host and the three views
    const auto root = qEnvironmentVariable("TEST_TMPDIR") + "/plugins", run = qEnvironmentVariable("RUN");
    const QString view = argv[2], broken = argv[3], future = argv[4];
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
    ivx::Platform platform;
    platform.facilities = {"ivx-view/1"};
    platform.services["mpd"] = {"mpd.service", "unix:///run/mpd/socket", "Music"};
    ivx::Registry core;
    int changes = 0;
    QObject::connect(&core, &ivx::Registry::changed, [&] { ++changes; });
    QMap<QString, ivx::Registry::Found> found;
    for (const auto& f : core.discoverPlugins({root}, run, [&] { return platform; })) {
        std::printf("  %s: %s %s\n", qPrintable(f.name),
                    f.outcome == Outcome::Loaded ? "loaded" : f.outcome == Outcome::Skipped ? "skipped" : "refused",
                    qPrintable(f.reason));
        found[f.name] = f;
    }
    CHECK(found.size() == 8 && (core.ids() == QStringList{"broken", "test-radio"}));
    CHECK(found["test-radio"].outcome == Outcome::Loaded && found["elsewhere"].outcome == Outcome::Skipped);
    CHECK(found["future"].reason.contains("org.ivx.hmi.View/1") && found["borrowed"].reason.contains("another plugin"));
    CHECK(found["samemodule"].reason.contains("Broken.View is taken") && found["needy"].reason.contains("audio-focus/1"));
    CHECK(found["empty"].outcome == Outcome::Refused);
    CHECK(core.isPlugin("test-radio") && !core.isPlugin("nothing") && core.state("test-radio") == State::Registered);
    CHECK(core.manifest("test-radio")["ui"].toObject()["name"] == "Test radio");
    for (const auto& f : core.discoverPlugins({root}, run, [&] { return platform; })) CHECK(f.outcome != Outcome::Loaded);
    {
        // Two roots: what the image has stays the image's, though its own is refused.
        const auto added = root + "-installed";
        CHECK(install(added, "borrowed", view, manifest("borrowed", "Other.View")));
        CHECK(install(added, "test-radio", view, manifest("test-radio", "TestRadio.View")));
        ivx::Registry two;
        QMap<QString, QString> last;
        for (const auto& f : two.discoverPlugins({root + "/none", added}, run, [&] { return platform; })) last[f.name] = f.reason;
        CHECK(two.ids() == QStringList{"test-radio"} && last["test-radio"].isEmpty());
        ivx::Registry both;
        for (const auto& f : both.discoverPlugins({root, added}, run, [&] { return platform; })) last[f.name] = f.reason;
        CHECK(last["borrowed"] == ivx::Shadowed && last["test-radio"] == ivx::Shadowed && both.ids() == core.ids());
    }
    std::puts("PASS PL-01 discovery: one bad plugin does not hold back another");

    // PL-02: activation. Checked again against the device as it is now; a view that
    // does not load fails its plugin alone.
    platform.services.clear();
    CHECK(!core.initialize("test-radio") && wait([&] { return core.state("test-radio") == State::Failed; }));
    CHECK(core.error("test-radio").contains("mpd is not on this device"));
    platform.services["mpd"] = {"mpd.service", "unix:///run/mpd/socket", "Music"};
    CHECK(core.initialize("broken") && wait([&] { return core.state("broken") == State::Failed; }));
    if (!core.error("broken").contains("IvxMissing")) qCritical() << core.error("broken");
    CHECK(core.error("broken").contains("IvxMissing"));
    CHECK(!core.initialize("test-radio", {}, nullptr));  // the fixture's way in is not a plugin's
    CHECK(core.initialize("test-radio") && wait([&] { return core.state("test-radio") == State::Ready; }));
    std::puts("PASS PL-02 activation: a system part gone since discovery, a broken view");

    // PL-03: no host yet. The view shows and says so.
    QPointer<QQuickItem> panel = core.present("test-radio", "full");
    CHECK(panel);
    auto shown = [&] { return panel ? panel->property("shown").toString() : QString("gone"); };
    auto shows = [&](const char* text, int ms = 3000) {
        if (wait([&] { return shown() == text; }, ms)) return true;
        qCritical() << "shown" << shown() << "expected" << text;
        return false;
    };
    auto was = [&](const char* text) {
        return wait([&] { return panel && panel->property("past").toString().contains(text); });
    };
    CHECK(shows("away|-|-") && !core.available("test-radio") && core.state("test-radio") == State::Active);
    Host host(argv[1], run + "/test-radio/ui.sock");
    QTest::qWait(8500);  // six tries: as many connections as Qt keeps
    CHECK(host.start(state("a", 3, "playing")));
    CHECK(shows("up|playing|3", 6000) && core.available("test-radio"));
    CHECK(host.seen.indexOf("GET /ui/events") < host.seen.indexOf("GET /ui/state"));
    std::puts("PASS PL-03 a host that comes much later is found; events are opened before the state is read");

    // PL-04: the revision rule.
    const auto reads = [&] { return host.count("GET /ui/state"); };
    CHECK(reads() == 1);
    host.tell("event " + state("a", 4, "stopped"));
    CHECK(shows("up|stopped|4") && reads() == 1);
    host.tell("event " + state("a", 4, "twice"));
    host.tell("event " + state("a", 2, "old"));
    host.tell("raw : still here\\n\\n");
    host.tell("raw data: {\"kind\":\"no state\"}\\n\\n");
    host.tell("event " + state("a", 5, "starting"));
    CHECK(shows("up|starting|5") && reads() == 1);
    host.tell("state " + state("a", 9, "playing"));
    host.tell("event " + state("a", 8, "gap"));
    CHECK(shows("up|playing|9") && reads() == 2);
    host.tell("state " + state("b", 1, "stopped"));
    host.tell("event " + state("b", 1, "other start"));
    CHECK(shows("up|stopped|1") && reads() == 3);
    // An event told while the state is being read is newer than the answer.
    host.tell("hold");
    host.tell("event " + state("b", 7, "gap"));
    CHECK(wait([&] { return reads() == 4; }));
    host.tell("event " + state("b", 8, "during"));
    host.tell("state " + state("b", 7, "before"));
    QTest::qWait(100);
    host.tell("release");
    CHECK(wait([&] { return reads() == 5; }));
    host.tell("state " + state("b", 8, "after"));
    host.tell("event " + state("b", 10, "gap"));
    CHECK(shows("up|after|8"));
    // A restarted module tells nothing of itself; its host does, also while the state is read.
    const auto so = reads();
    host.tell("state " + state("c", 0, "fresh"));
    host.tell("raw data: {\"kind\":\"plugin_restarted\",\"data\":{\"count\":1,\"why\":\"x\"}}\\n\\n");
    CHECK(shows("up|fresh|0") && reads() == so + 1);
    host.tell("hold");
    host.tell("event " + state("c", 5, "gap"));
    CHECK(wait([&] { return reads() == so + 2; }));
    host.tell("raw data: {\"kind\":\"plugin_restarted\",\"data\":{\"count\":2,\"why\":\"x\"}}\\n\\n");
    QTest::qWait(100);
    host.tell("release");
    CHECK(wait([&] { return reads() == so + 3; }));
    host.tell("state " + state("b", 8, "after"));
    host.tell("event " + state("b", 8, "another start"));
    CHECK(shows("up|after|8"));
    std::puts("PASS PL-04 next applied, old ignored; a gap, another start, a restart and a race read the state again");

    // PL-05: calls.
    auto sent = [&](const char* method, const char* route, const QVariantMap& body = {}) {
        QVariant out;
        panel->setProperty("answers", 0);
        if (QByteArray(method) == "send")
            QMetaObject::invokeMethod(panel, method, Q_RETURN_ARG(QVariant, out), Q_ARG(QVariant, route), Q_ARG(QVariant, body));
        else QMetaObject::invokeMethod(panel, method, Q_RETURN_ARG(QVariant, out), Q_ARG(QVariant, route));
        return out.toBool();
    };
    auto answered = [&](const char* text, int ms = 2000) {
        if (wait([&] { return panel->property("answers").toInt() == 1; }, ms) && panel->property("answered") == text) return true;
        qCritical() << "answered" << panel->property("answers") << panel->property("answered") << "expected" << text;
        return false;
    };
    host.tell("answer 200 {\"start\":\"b\",\"revision\":99,\"stations\":[\"one\"]}");
    CHECK(sent("read", "/ui/stations") && answered("200 {\"revision\":99,\"start\":\"b\",\"stations\":[\"one\"]}"));
    CHECK(shown() == "up|after|8");  // an answer is not the state
    host.tell("answer 409 {\"error\":\"no such station\"}");
    CHECK(sent("send", "/ui/play", {{"station", "x"}}) && answered("409 {\"error\":\"no such station\"}"));
    CHECK(host.seen.contains("POST /ui/play {\"station\":\"x\"}"));
    CHECK(!sent("send", "/ui/volume") && !sent("read", "/ui/state") && !sent("send", "/ui/play", {{"x", QString(70000, 'x')}}));
    CHECK(host.count("/ui/volume") == 0 && host.count("POST /ui/play") == 1);
    host.tell("mode close");
    CHECK(sent("send", "/ui/play") && answered("0 undefined"));
    QTest::qWait(300);
    CHECK(host.count("POST /ui/play") == 2);  // not repeated
    host.tell("mode big");
    QElapsedTimer clock;
    clock.start();
    CHECK(sent("read", "/ui/stations") && answered("0 undefined") && clock.elapsed() < 600);  // cut off, not waited for
    host.tell("mode mute");
    clock.start();
    CHECK(sent("send", "/ui/play") && answered("0 undefined") && clock.elapsed() >= 700 && clock.elapsed() < 4000);
    CHECK(shown() == "up|after|8" && host.count("POST /ui/play") == 3);
    for (int i = 0; i < 8; ++i) CHECK(sent("send", "/ui/play"));
    CHECK(!sent("send", "/ui/play"));  // eight under way
    CHECK(wait([&] { return panel->property("answers").toInt() == 8; }));
    host.tell("mode ok");
    CHECK(sent("send", "/ui/play") && answered("409 {\"error\":\"no such station\"}"));
    std::puts("PASS PL-05 calls: only declared routes, bounded in time, size and number, never repeated");

    // PL-06: the host goes. What was shown stays, marked, and comes back right.
    host.tell("mode late");
    const int posts = host.count("POST /ui/play");
    CHECK(sent("send", "/ui/play") && wait([&] { return host.count("POST /ui/play") == posts + 1; }));
    host.tell("drop");  // the events only: the call is still under way
    CHECK(shows("away|after|8"));
    host.tell("late 200 {\"late\":true}");
    CHECK(answered("200 {\"late\":true}"));
    host.tell("mode ok");
    CHECK(shows("up|after|8", 6000));
    host.kill();
    CHECK(shows("away|after|8") && !core.available("test-radio") && core.state("test-radio") == State::Active);
    CHECK(!sent("send", "/ui/play"));
    CHECK(host.start(state("c", 1, "playing")) && shows("up|playing|1", 6000));
    panel->setProperty("past", "");
    host.tell("drop");
    CHECK(was("away|playing|1") && shows("up|playing|1", 6000) && host.count("GET /ui/state") == 2);
    panel->setProperty("past", "");
    host.tell("raw data: " + QByteArray(70000, 'x'));
    CHECK(was("away|playing|1") && shows("up|playing|1", 6000));
    host.tell("state {\"state\":\"no number\"}");
    panel->setProperty("past", "");
    host.tell("drop");
    CHECK(shows("away|playing|1"));
    QTest::qWait(1500);
    CHECK(shown() == "away|playing|1");
    std::puts("PASS PL-06 a call outlives the events; a host killed, restarted, dropping, flooding, or without a revision");

    // PL-07: leaving. The answer of a call under way is not delivered, the host
    // lives on, and a new activation starts clean.
    host.tell("state " + state("c", 5, "playing"));
    CHECK(shows("up|playing|5", 8000));
    host.tell("mode mute");
    CHECK(sent("send", "/ui/play"));
    CHECK(core.deactivate("test-radio") && wait([&] { return core.state("test-radio") == State::Registered; }) && !panel);
    CHECK(host.process->state() == QProcess::Running);
    const int before = host.count("GET /ui/events");
    QTest::qWait(700);
    CHECK(host.count("GET /ui/events") == before);
    host.tell("deaf");
    CHECK(core.initialize("test-radio") && wait([&] { return core.state("test-radio") == State::Ready; }));
    panel = core.present("test-radio", "full");
    CHECK(panel && shown() == "connecting|-|-");
    CHECK(shows("away|-|-", 4500));  // a host that accepts and says nothing
    CHECK(core.setEnabled("test-radio", false) && wait([&] { return core.state("test-radio") == State::Disabled; }));
    CHECK(!core.initialize("test-radio") && core.remove("test-radio") && core.remove("broken") && core.ids().isEmpty());
    CHECK(changes > 0);
    std::puts("PASS PL-07 leaving drops the link and leaves the host alone; a silent host is away");
}
