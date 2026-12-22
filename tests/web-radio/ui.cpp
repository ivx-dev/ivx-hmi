// The web radio's view in the System UI, against a fake plugin host that answers as
// the module does (nina-radio-plugin, /ui routes):
//   web_radio_ui_check FAKE-HOST VIEW BROKEN-VIEW AUDIOD-FIXTURE FM-APP FM-BACKEND FM-SCAFFOLD
#include "../audiod/Fixture.h"
#include "Shell.h"
#include <QGuiApplication>
#include <QSet>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

namespace {

QByteArray radio(int revision, const char* what, const char* station = "", const char* name = "",
                 const char* warning = "", const char* start = "a") {
    QJsonObject o{{"start", start}, {"revision", revision}, {"state", what},
                  {"asked", QByteArray(what) == "stopped" ? "stopped" : "playing"}};
    if (*station) o["station"] = station;
    if (*name) o["name"] = name;
    if (*warning) o["warning"] = QString::fromUtf8(warning);
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

constexpr char Stations[] = R"({"revision":1,"start":"a","stations":[{"id":"groove-salad","name":"SomaFM Groove Salad","genre":"ambient"},)"
    R"({"id":"drone-zone","name":"SomaFM Drone Zone","genre":"ambient"},{"id":"secret-agent","name":"SomaFM Secret Agent","genre":"lounge"%1},)"
    R"({"id":"radio-paradise","name":"Radio Paradise","genre":"eclectic"},{"id":"swiss-jazz","name":"Radio <b>Swiss</b> Jazz","genre":"jazz"}]})";

QByteArray stations(bool aside = false) { return QByteArray(Stations).replace("%1", aside ? ",\"aside\":true" : ""); }

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 8);
    const auto run = qEnvironmentVariable("RUN"), out = qEnvironmentVariable("OUT");
    const auto plugins = run + "/plugins";
    CHECK(installAudio(run) && QDir(plugins).removeRecursively());  // the platform's table alone
    const QByteArray system = "needs: [ivx-view/1, audio-focus/1]\n"
                              "system: {services: [{name: mpd, provided_by: image, audio: {role: Music}}]}\n";
    CHECK(install(plugins, "web-radio", argv[2],
                  "name: web-radio\ntargets: [ivx]\n" + system +
                  "module: {routes: [/ui/state, /ui/stations, /ui/play, /ui/next, /ui/stop], limits: {call_ms: 500}}\n"
                  "view:\n  title: Internet radio\n  library: view.so\n  qml: WebRadio.View\n  icon: radio\n  order: 20\n"
                  "  presentations: [{id: full, kind: full}, {id: card, kind: card, region: media}]\n"
                  "  ui: [/ui/stations, /ui/play, /ui/next, /ui/stop]\n"));
    CHECK(install(plugins, "broken", argv[3], manifest("broken", "Broken.View", system).replace("order: 20", "order: 60")
                                                  .replace("title: Test radio", "title: Broken")
                                                  .replace(", {id: card, kind: card, region: media}", "")));
    Service audio(argv[4], run);
    CHECK(audio.start());
    qputenv("IVX_AUDIO_BACKEND", "service");
    qputenv("IVX_AUDIO_SOCKET", audio.socket.toUtf8());

    Host host(argv[1], run + "/web-radio/ui.sock");
    CHECK(host.start(radio(1, "stopped")));
    host.tell("on /ui/stations 200 " + stations());
    ivx::ui::Shell shell;
    CHECK(shell.discover(argv[5], argv[6], QString(argv[7]) + "/manifest.json"));
    const auto platform = [&] { return ivx::readPlatform(run + "/services", {"ivx-view/1", "audio-focus/1"}); };
    for (const auto& found : shell.core.discoverPlugins({plugins}, run, platform)) {
        if (!found.reason.isEmpty()) qCritical() << found.name << found.reason;
        CHECK(found.outcome == ivx::PluginRead::Loaded);
    }
    CHECK(shell.load() && QTest::qWaitForWindowExposed(shell.window));

    auto wait = [](auto condition, int ms = 4000) { return QTest::qWaitFor(condition, ms); };
    QQuickItem* view = nullptr;  // the card or the panel under test
    auto part = [&](const QString& name) { return view ? ivx::ui::find(view, "web-radio." + name) : nullptr; };
    auto says = [&](const char* name, const QString& text) {
        const bool ok = wait([&] { return part(name) && part(name)->property("text").toString() == text; });
        if (!ok) qCritical() << name << "says" << (part(name) ? part(name)->property("text").toString() : "nothing") << "not" << text;
        return ok;
    };
    auto clickAt = [&](QQuickItem* item) {
        if (!item || !item->isVisible()) return false;
        QTest::mouseClick(shell.window, Qt::LeftButton, {},
                          item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
        return true;
    };
    auto press = [&](const QString& name) { return wait([&] { return part(name) && part(name)->isEnabled(); }) && clickAt(part(name)); };
    auto shot = [&](const char* name) {
        QTest::qWait(60);
        if (!out.isEmpty()) shell.window->grabWindow().save(out + "/web-radio-" + name + ".png");
    };

    // ---- Home: the card has the media slot, the FM fixture stays in the launcher.
    if (!wait([&] { return (view = shell.host.card("web-radio")); })) qCritical() << shell.core.error("web-radio");
    CHECK(view);
    CHECK(view->parentItem() == shell.item("slot.media.0") && !shell.host.card("radio"));
    CHECK(shell.item("launcher.radio")->isVisible() && shell.item("launcher.web-radio")->isVisible());
    CHECK(says("status", "Stopped") && says("title", "SomaFM Groove Salad"));  // what play will start
    CHECK(!part("next")->isEnabled());
    shot("card-stopped");
    std::puts("PASS WR-01 the card has Home's media slot; it names what play will start");

    // ---- A call: pending until the event, and only the event changes what is shown.
    host.tell("hold");  // nothing but the events tells it
    host.tell("on /ui/play 200 " + radio(2, "starting", "groove-salad", "SomaFM Groove Salad"));
    CHECK(press("play") && wait([&] { return host.seen.contains("POST /ui/play {\"station\":\"groove-salad\"}"); }));
    QTest::qWait(200);
    CHECK(says("status", "Stopped") && !part("play")->isEnabled());
    clickAt(part("play"));
    QTest::qWait(100);
    CHECK(host.count("POST /ui/play") == 1);
    host.tell("event " + radio(2, "starting", "groove-salad", "SomaFM Groove Salad"));
    CHECK(says("status", "Starting…") && wait([&] { return part("play")->isEnabled(); }));
    shot("card-starting");
    host.tell("event " + radio(3, "playing", "groove-salad", "SomaFM Groove Salad"));
    CHECK(says("status", "Playing") && says("title", "SomaFM Groove Salad"));
    shot("card-playing");
    host.tell("release");
    std::puts("PASS WR-02 a press is pending until the module's event, sent once, never shown as done before it");

    // ---- What the person can tell apart.
    QSet<QString> lines{"Stopped", "Starting…", "Playing"};
    host.tell("event " + radio(4, "paused", "groove-salad", "SomaFM Groove Salad"));
    CHECK(says("status", "Paused by the car. It goes on by itself."));
    lines << part("status")->property("text").toString();
    shot("card-paused");
    host.tell("event " + radio(5, "waiting", "groove-salad", "SomaFM Groove Salad"));
    CHECK(says("status", "Waiting for another sound to end…"));
    lines << part("status")->property("text").toString();
    host.tell("on /ui/stations 200 " + stations(true));
    const char* silent = "SomaFM Secret Agent: the station gave no sound in 8 seconds. Choose another station.";
    host.tell("event " + radio(6, "stopped", "", "", silent));
    CHECK(says("status", silent) && says("title", "SomaFM Groove Salad"));  // the last one heard, to go on with
    lines << part("status")->property("text").toString();
    CHECK(lines.size() == 6);
    shot("card-failed");
    host.tell("event " + radio(7, "tuning", "groove-salad", "SomaFM Groove Salad"));  // a word of a later module
    CHECK(wait([&] { return part("status")->property("text").toString() == ""; }));
    std::puts("PASS WR-03 stopped, starting, playing, paused by the car, waiting and failed each say so");

    // ---- A refusal and a silence come from the answer; then the state has the word again.
    host.tell("event " + radio(8, "stopped"));
    host.tell("on /ui/play 409 {\"error\":\"The player is not there\",\"state\":{}}");
    CHECK(says("status", "Stopped") && press("play") && says("status", "The player is not there"));
    CHECK(wait([&] { return part("play")->isEnabled(); }));
    host.tell("event " + radio(9, "playing", "drone-zone", "SomaFM Drone Zone"));
    CHECK(says("status", "Playing") && says("title", "SomaFM Drone Zone"));
    host.tell("mode mute");
    CHECK(press("next") && says("status", "The radio did not answer."));  // the bound of a call
    CHECK(part("play")->isEnabled() && says("title", "SomaFM Drone Zone"));
    CHECK(wait([&] { return part("status")->property("text") == "Playing"; }, 6000));  // it still does
    host.tell("mode ok");
    std::puts("PASS WR-04 a refused call says why; an unanswered one gives the buttons back");

    // ---- Full: the stations.
    CHECK(clickAt(shell.item("launcher.web-radio")) && wait([&] { return shell.host.active() == "web-radio.full"; }));
    view = shell.host.full();
    CHECK(says("title", "SomaFM Drone Zone") && says("status", "Playing"));
    CHECK(wait([&] { return part("station.swiss-jazz") != nullptr; }));
    CHECK(!part("station.drone-zone")->isEnabled());  // it plays already
    shot("panel-playing");
    host.tell("on /ui/play 200 " + radio(10, "starting", "swiss-jazz", "Radio Swiss Jazz"));
    CHECK(press("station.swiss-jazz") && wait([&] { return host.seen.contains("{\"station\":\"swiss-jazz\"}"); }));
    host.tell("event " + radio(10, "starting", "swiss-jazz", "Radio <b>Swiss</b> Jazz"));
    CHECK(says("title", "Radio <b>Swiss</b> Jazz"));
    CHECK(part("title")->property("textFormat").toInt() == 0);  // Text.PlainText
    host.tell("on /ui/next 200 " + radio(11, "starting", "radio-paradise", "Radio Paradise"));
    CHECK(press("next") && wait([&] { return host.count("POST /ui/next") == 2; }));
    host.tell("event " + radio(11, "starting", "radio-paradise", "Radio Paradise"));
    host.tell("on /ui/stop 200 " + radio(12, "stopped"));
    CHECK(press("play") && wait([&] { return host.count("POST /ui/stop") == 1; }));  // it plays: the button stops
    host.tell("event " + radio(12, "stopped"));
    CHECK(says("status", "Stopped") && says("title", "Radio Paradise"));  // the last one, not the list's first
    // The next warning brings the list again, with the station that gave no sound.
    const int reads = host.count("GET /ui/stations");
    host.tell("event " + radio(13, "stopped", "", "", silent));
    CHECK(wait([&] { return host.count("GET /ui/stations") > reads; }) && says("status", silent));
    shot("panel-failed");
    std::puts("PASS WR-05 full: the stations, one chosen, next, stop; names are never markup");

    // ---- An answer that comes after the link was lost belongs to nobody any more.
    const auto playing = radio(14, "playing", "groove-salad", "SomaFM Groove Salad");
    host.tell("state " + playing);
    host.tell("event " + playing);
    CHECK(says("status", "Playing"));
    host.tell("mode late");
    CHECK(press("next") && wait([&] { return host.count("POST /ui/next") == 3; }));
    host.tell("drop");
    CHECK(wait([&] { return part("status")->property("text").toString().contains("not answering"); }));
    CHECK(says("status", "Playing") && press("next") && wait([&] { return host.count("POST /ui/next") == 4; }));
    host.tell("late 409 {\"error\":\"an old refusal\"}");
    QTest::qWait(150);
    CHECK(!host.seen.contains("nobody to answer"));  // it was still open: the answer did arrive
    CHECK(says("status", "Playing") && !part("next")->isEnabled());  // the new press is still pending
    host.tell("late 409 {\"error\":\"the new refusal\"}");
    CHECK(says("status", "the new refusal") && part("next")->isEnabled());
    host.tell("mode ok");
    std::puts("PASS WR-08 the late answer to a press before the link was lost does not touch the new one");

    // ---- The plugin's host goes while it plays: old, not stopped. It comes back.
    host.tell("event " + radio(15, "playing", "groove-salad", "SomaFM Groove Salad"));
    CHECK(says("status", "Playing"));
    host.kill();
    CHECK(says("status", "The radio is not answering. This may be old.") && says("title", "SomaFM Groove Salad"));
    CHECK(!part("play")->isEnabled() && !part("next")->isEnabled() && !part("station.swiss-jazz")->isEnabled());
    shot("panel-away");
    CHECK(host.start(radio(1, "playing", "radio-paradise", "Radio Paradise", "", "b")));
    host.tell("on /ui/stations 200 " + stations());
    CHECK(wait([&] { return part("title")->property("text") == "Radio Paradise"; }, 6000) && says("status", "Playing"));
    CHECK(wait([&] { return part("play")->isEnabled(); }));
    std::puts("PASS WR-06 its host away: the last state, said to be old; back with a new start");

    // ---- A plugin plays and its view is broken: what the person can still do.
    Client player(audio.socket, "broken");
    CHECK(player.next()["event"] == "Hello" && player.reason({{"op", "RegisterStream"}, {"stream", "mpd"}}) == "None");
    audio.tell("play mpd.service");
    CHECK(player.ask({{"op", "RequestFocus"}, {"stream", "mpd"}, {"mode", "GAIN"}})["state"] == "Pending");
    CHECK(audio.heard("mpd.service", 1));
    auto status = [&] { return shell.item("status")->property("text").toString(); };
    CHECK(shell.item("launcher.broken")->isVisible() && clickAt(shell.item("launcher.broken")));
    CHECK(wait([&] { return status().contains("broken"); }));
    CHECK(wait([&] { return shell.item("launcher.broken")->property("text") == "Broken: failed"; }));
    CHECK(shell.item("launcher.web-radio")->property("text") == "Internet radio");
    CHECK(shell.core.state("broken") == ivx::Registry::State::Failed && shell.host.active() != "broken.full");
    shot("broken-view");
    CHECK(audio.heard("mpd.service", 1));  // the view's failure is not the sound's
    auto volume = [&](const char* text) {
        return wait([&] { return shell.item("volume")->property("text").toString() == text; });
    };
    CHECK(volume("50%") && clickAt(shell.item("volume.down")) && volume("45%"));
    CHECK(clickAt(shell.item("volume.mute")) && volume("muted"));
    std::puts("PASS WR-07 a playing plugin with a broken view: the launcher says it failed, volume and mute work");
    return 0;
}
