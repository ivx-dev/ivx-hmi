// The System UI as a client of the audio service: audio_service_ui_check IVX-AUDIOD-FIXTURE
#include "Fixture.h"
#include "Shell.h"
#include <QGuiApplication>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <cmath>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 2);
    const QString root = qEnvironmentVariable("RUN");
    CHECK(installAudio(root));
    Service service(argv[1], root);
    qputenv("IVX_AUDIO_BACKEND", "service");
    qputenv("IVX_AUDIO_SOCKET", service.socket.toUtf8());

    auto shell = std::make_unique<ivx::ui::Shell>();
    auto item = [&](const char* name) { return shell->item(name); };
    auto click = [&](const char* name) {
        auto* i = item(name);
        QTest::mouseClick(shell->window, Qt::LeftButton, {}, i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint());
    };
    auto shows = [&](const char* text) {
        return QTest::qWaitFor([&] { return item("volume")->property("text").toString() == text; }, 4000);
    };
    auto audible = [&](bool on) {
        return QTest::qWaitFor([&] {
            const auto a = shell->host.projection().audible;
            return (std::find(a.begin(), a.end(), "activity:web-radio") != a.end()) == on;
        }, 4000);
    };
    CHECK(shell->load() && QTest::qWaitForWindowExposed(shell->window));

    // ---- No service yet: it says so, a press does nothing, and it keeps trying.
    CHECK(item("audio.backend")->isVisible() && item("audio.backend")->property("text") == "no audio");
    CHECK(shell->audio.error() == "no audio service");
    click("volume.up");
    CHECK(shell->audio.setMute(true) == int(ivx::audio::Reason::BackendFailed));
    CHECK(service.start());
    CHECK(shows("50%") && item("audio.backend")->property("text") == "sim" && shell->audio.error().isEmpty());

    // ---- The master control works through the service, the confirmed value shows.
    click("volume.up");
    click("volume.up");
    CHECK(shows("60%"));
    click("volume.mute");
    CHECK(shows("muted"));
    click("volume.mute");
    CHECK(shows("60%"));
    shell->audio.applyBinding({"systemui.master", 9});  // one the service did not install
    const auto before = shell->audio.snapshot().revision;
    service.tell("prompt");  // a new state does not put it right
    service.tell("end");
    CHECK(QTest::qWaitFor([&] { return shell->audio.snapshot().revision > before; }, 3000));
    click("volume.up");
    CHECK(QTest::qWaitFor([&] { return shell->audio.trace().last().contains("StaleBinding"); }, 3000));
    CHECK(shows("60%"));
    shell->audio.applyBinding({"systemui.master", 1});
    std::puts("PASS no service, then one: volume and mute through the port, a wrong binding refused");

    // ---- L8 hears of a plugin's sound; the service hears of L8's activity.
    Client radio(service.socket, "web-radio");
    service.tell("play mpd.service");
    CHECK(radio.next()["event"] == "Hello" && radio.reason({{"op", "RegisterStream"}, {"stream", "mpd"}}) == "None");
    CHECK(audible(false));
    CHECK(radio.ask({{"op", "RequestFocus"}, {"stream", "mpd"}, {"mode", "GAIN"}})["state"] == "Pending");
    CHECK(audible(true) && service.heard("mpd.service", 1));

    // ---- The System UI goes and comes back while the radio plays.
    shell.reset();
    QTest::qWait(300);
    CHECK(service.heard("mpd.service", 1));
    shell = std::make_unique<ivx::ui::Shell>();
    CHECK(shell->load() && shows("60%") && audible(true));
    CHECK(service.heard("mpd.service", 1));
    CHECK(radio.told("Pending", "None", "None") && radio.told("Active", "Granted", "None") && radio.quiet());
    std::puts("PASS the System UI restarts while the radio plays: the sound goes on, the state is back");

    // ---- The service goes: nothing is said to be heard. A new one is found.
    service.kill();
    CHECK(audible(false) && item("audio.backend")->property("text") == "no audio" && shows("60%"));
    CHECK(shell->audio.error() == "no audio service" && shell->audio.snapshot().streams.empty());
    CHECK(service.start());
    CHECK(shows("50%") && item("audio.backend")->property("text") == "sim");  // the simulated graph starts afresh
    click("volume.down");
    CHECK(shows("45%"));
    std::puts("PASS the service restarts: the System UI says no audio, then follows the new one");
    return 0;
}
