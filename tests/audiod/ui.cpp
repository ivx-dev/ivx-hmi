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
    auto shows = [&](int percent, bool muted = false) {  // no control on the screen: a key or Nina asks for it
        return QTest::qWaitFor([&] {
            return qRound(shell->audio.baseGain() * 100) == percent && shell->audio.muted() == muted;
        }, 4000);
    };
    auto audible = [&](bool on) {
        return QTest::qWaitFor([&] {
            const auto a = shell->host.projection().audible;
            return (std::find(a.begin(), a.end(), "activity:web-radio") != a.end()) == on;
        }, 4000);
    };
    CHECK(shell->load() && QTest::qWaitForWindowExposed(shell->window));

    // ---- No service yet: it says so, a press does nothing, and it keeps trying.
    CHECK(shell->audio.backendName() != "simulated" && shell->audio.backendName() != "pipewire");
    CHECK(shell->audio.error() == "no audio service");
    shell->audio.stepVolume(1);
    CHECK(shell->audio.setMute(true) == int(ivx::audio::Reason::BackendFailed));
    CHECK(service.start());
    CHECK(shows(50) && shell->audio.backendName() == "simulated" && shell->audio.error().isEmpty());

    // ---- The master control works through the service, the confirmed value shows.
    shell->audio.stepVolume(1);
    shell->audio.stepVolume(1);
    CHECK(shows(60));
    shell->audio.setMute(true);
    CHECK(shows(60, true));
    shell->audio.setMute(false);
    CHECK(shows(60));
    shell->audio.applyBinding({"systemui.master", 9});  // one the service did not install
    const auto before = shell->audio.snapshot().revision;
    service.tell("prompt");  // a new state does not put it right
    service.tell("end");
    CHECK(QTest::qWaitFor([&] { return shell->audio.snapshot().revision > before; }, 3000));
    shell->audio.stepVolume(1);
    CHECK(QTest::qWaitFor([&] { return shell->audio.trace().last().contains("StaleBinding"); }, 3000));
    CHECK(shows(60));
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
    CHECK(shell->load() && shows(60) && audible(true));
    CHECK(service.heard("mpd.service", 1));
    CHECK(radio.told("Pending", "None", "None") && radio.told("Active", "Granted", "None") && radio.quiet());
    std::puts("PASS the System UI restarts while the radio plays: the sound goes on, the state is back");

    // ---- The service goes: nothing is said to be heard. A new one is found.
    service.kill();
    CHECK(audible(false) && shell->audio.backendName() != "simulated" && shows(60));
    CHECK(shell->audio.error() == "no audio service" && shell->audio.snapshot().streams.empty());
    CHECK(service.start());
    CHECK(shows(50) && shell->audio.backendName() == "simulated");  // the simulated graph starts afresh
    shell->audio.stepVolume(-1);
    CHECK(shows(45));
    std::puts("PASS the service restarts: the System UI says no audio, then follows the new one");

    // ---- Who may hear the microphone. This service does not decide it: a tap on her orb says nothing to it.
    const auto tap = [&] {  // on the screen, as a finger does
        shell->host.minimize();
        auto* orb = shell->item("orb");
        if (!QTest::qWaitFor([&] { return orb && orb->isVisible(); }, 3000)) return false;
        QTest::mouseClick(shell->window, Qt::LeftButton, {}, orb->mapToScene(QPointF(orb->width() / 2, orb->height() / 2)).toPoint());
        return QTest::qWaitFor([&] { return shell->layout.personaExpanded(); }, 3000);
    };
    const auto traced = [&](const char* what) { return !shell->audio.trace().filter(what).isEmpty(); };
    CHECK(shell->audio.capture().isEmpty() && tap() && !shell->audio.muteMicrophone(true));
    QTest::qWait(200);
    CHECK(!traced("l7.turned-to") && !traced("aud.answer InvalidValue"));
    service.kill();
    CHECK(QTest::qWaitFor([&] { return shell->audio.backendName() == "none"; }, 3000));

    // ---- One that does (--audio-capture).
    Service decides(argv[1], root, {"--audio-capture", root + "/capture.json"});
    CHECK(decides.start());
    decides.tell("mic on");
    const auto is = [&](const char* key, const QJsonValue& value) {
        return QTest::qWaitFor([&] { return shell->audio.capture()[key] == value; }, 5000);
    };
    CHECK(is("device", true) && is("muted", false) && is("activated", QJsonArray{"nina"}));
    Client nina(decides.socket, "Nina");
    const auto asks = [&] { return nina.reason({{"op", "RequestCapture"}, {"stream", "nina"}, {"purpose", "Wake"}}); };
    CHECK(nina.next()["event"] == "Hello" && nina.reason({{"op", "RegisterStream"}, {"stream", "nina"}}) == "None");
    CHECK(asks() == "None" && is("hearing", QJsonArray{"nina"}));
    CHECK(shell->audio.muteMicrophone(true) && is("muted", true) && is("hearing", QJsonArray{}) && asks() == "Muted");
    CHECK(shell->audio.muteMicrophone(false) && is("muted", false) && asks() == "NotActivated");  // the mute's end is no turning to her
    shell->host.minimize();
    QTest::qWait(200);
    CHECK(asks() == "NotActivated");  // nor is making her small
    CHECK(tap() && is("activated", QJsonArray{"nina"}) && asks() == "None" && is("hearing", QJsonArray{"nina"}));
    decides.tell("ring");
    CHECK(is("hearing", QJsonArray{}) && tap() && asks() == "InCall");  // a tap during a call
    decides.tell("hangup");
    // Over: her name again with no tap; what is said to her still wants one, or her name.
    const auto speech = [&] { return nina.reason({{"op", "RequestCapture"}, {"stream", "nina"}, {"purpose", "Speech"}}); };
    CHECK(speech() == "NotActivated" && asks() == "None" && is("hearing", QJsonArray{"nina"}));
    CHECK(tap() && is("activated", QJsonArray{"nina"}));
    decides.kill();
    CHECK(QTest::qWaitFor([&] { return shell->audio.capture().isEmpty(); }, 3000) && !shell->audio.muteMicrophone(true));
    std::puts("PASS the microphone: a tap on her orb lets her ask again after a mute, and after a call her name alone does without it; a service that does not decide is told nothing");
    return 0;
}
