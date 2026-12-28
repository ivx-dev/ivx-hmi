// The web radio's view in the System UI. The radio is a stand-in at the place where IVI
// Core meets the view node (ViewLink.h), so every state can be shown and every answer
// held back; the real nodes are tests/node-plugin's.
//   web_radio_ui_check RADIO-YAML RADIO-QML BROKEN-VIEW AUDIOD-FIXTURE FM-APP FM-BACKEND FM-SCAFFOLD
#include "../audiod/Fixture.h"
#include "Shell.h"
#include <QGuiApplication>
#include <QPluginLoader>
#include <QResource>
#include <QSet>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

namespace {

QVariantMap radio(const char* what, const char* station = "", const char* name = "", const char* problem = "", const char* about = "", const char* before = "") {
    return {{"state", what}, {"station", station}, {"name", name}, {"problem", problem}, {"about", about}, {"before", before}, {"active", QByteArray(what) != "stopped"}};
}

QVariantMap done(const char* problem = "") { return {{"done", !*problem}, {"problem", problem}}; }

QVariantMap stations(bool aside = false) {
    QVariantList list;
    for (const auto& [id, name, genre] : {std::tuple("groove-salad", "SomaFM Groove Salad", "ambient"), {"drone-zone", "SomaFM Drone Zone", "ambient"},
                                          {"secret-agent", "SomaFM Secret Agent", "lounge"}, {"radio-paradise", "Radio Paradise", "eclectic"},
                                          {"swiss-jazz", "Radio <b>Swiss</b> Jazz", "jazz"}})
        list.append(QVariantMap{{"id", id}, {"name", name}, {"genre", genre}, {"aside", aside && QByteArray(id) == "secret-agent"}});
    return {{"done", true}, {"stations", list}};
}

struct Radio : ivx::PluginNodes {
    void restart(uint32_t) override {}
    const QString qml;
    ivx::ViewLink* link = nullptr;
    QStringList seen;               // "play groove-salad", "next", ...
    std::map<QString, quint64> open;  // the calls not answered yet, the last of each kind
    QVariantMap list = stations();

    explicit Radio(const QString& qml) : qml(qml) {}
    QString problem(const ivx::PluginManifest&) const override { return {}; }
    void know(const ivx::PluginManifest& p) override { attached(p.id, "a", {}); }
    bool serve(QString*) override { return true; }
    std::unique_ptr<View> load(const ivx::PluginManifest& plugin, ivx::ViewLink* to, QString* error) override {
        if (plugin.name != "web-radio") {  // the broken one: its library alone, which Core finds broken
            struct Library : View {
                QPluginLoader loader;
            };
            auto view = std::make_unique<Library>();
            view->loader.setFileName(plugin.library);
            if (!view->loader.load()) return *error = view->loader.errorString(), nullptr;
            return view;
        }
        struct Shown : View {
            QString qml;
            ~Shown() override { QResource::unregisterResource(qml); }
        };
        auto view = std::make_unique<Shown>();
        if (!QResource::registerResource(view->qml = qml)) return nullptr;
        link = to;
        link->wake = [this] {
            for (ivx::ViewCall c; link->next(&c);) {
                seen << (c.operation + " " + c.arguments["station"].toString()).trimmed();
                if (c.operation == "list") link->answered(c.id, true, list);
                else open[c.operation] = c.id;
            }
        };
        tell(1, radio("stopped"));
        link->reached(true);
        return view;
    }
    void tell(int revision, const QVariantMap& state) { link->told("a", quint64(revision), state, revision == 1); }
    void answer(const QString& call, const QVariantMap& reply) { link->answered(open.at(call), true, reply); }
};

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);  // what passed is seen after a crash too
    QGuiApplication app(argc, argv);
    CHECK(argc == 8);
    const auto run = qEnvironmentVariable("RUN"), out = qEnvironmentVariable("OUT");
    const auto plugins = run + "/plugins";
    CHECK(installAudio(run) && QDir(plugins).removeRecursively());  // the platform's table alone
    const QByteArray system = "needs: [ivx-view/1, audio-focus/1]\n"
                              "system: {services: [{name: mpd, provided_by: image, audio: {role: Music}}]}\n";
    QFile yaml(argv[1]);
    CHECK(yaml.open(QIODevice::ReadOnly) && install(plugins, "web-radio", argv[2], yaml.readAll().replace("libWebRadioView.so", "view.so")
        .replace("web-view/1, ", "").replace("kind: full, web: true, head: false}", "kind: full}")
        .replace("    - {id: pane, kind: pane, folded: stays, on_full: fold, priority: 2, web: true, head: false}\n", "")));  // no engine here: its QML panel, qml/Panel.qml
    CHECK(install(plugins, "broken", argv[3], manifest("broken", "Broken.View", system).replace("order: 20", "order: 60")
                                                  .replace("title: Test radio", "title: Broken")
                                                  .replace(", {id: card, kind: card}", "")));
    Service audio(argv[4], run);
    CHECK(audio.start());
    qputenv("IVX_AUDIO_BACKEND", "service");
    qputenv("IVX_AUDIO_SOCKET", audio.socket.toUtf8());

    ivx::ui::Shell shell;
    auto nodes = std::make_unique<Radio>(argv[2]);
    auto& host = *nodes;
    shell.core.useNodes(std::move(nodes));
    CHECK(shell.discover(argv[5], argv[6], QString(argv[7]) + "/manifest.json"));
    const auto platform = [&] { return ivx::readPlatform(run + "/services", {"ivx-view/1", "ivx-view/2", "audio-focus/1"}); };
    for (const auto& found : shell.core.discoverPlugins({plugins}, platform)) {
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

    // ---- Home: its card is there, the FM fixture stays in the launcher.
    if (!wait([&] { return (view = shell.host.card("web-radio")); })) qCritical() << shell.core.error("web-radio");
    CHECK(view);
    CHECK(view->parentItem() == shell.item("home.cards") && !shell.host.card("radio"));
    CHECK(shell.item("launcher.radio")->isVisible() && shell.item("launcher.web-radio")->isVisible());
    CHECK(says("line", "ask for a station") && !part("previous")->isEnabled());
    CHECK(!part("next")->isEnabled());
    shot("card-stopped");
    std::puts("PASS WR-01 its card is on Home; it names what play will start");

    // ---- A tap on its head opens it, the cross closes it: Home again, and it is not there twice.
    CHECK(press("head") && wait([&] { return shell.host.active() == "web-radio.full"; }));
    view = shell.host.full();
    CHECK(shell.host.stack().size() == 1);
    CHECK(wait([&] { return part("close") && part("close")->mapRectToScene(part("close")->boundingRect()).right() <= 940; }));
    CHECK(press("close"));
    CHECK(wait([&] { return shell.host.mode() == "home"; }));
    CHECK(shell.host.stack().isEmpty() && wait([&] { return (view = shell.host.card("web-radio")); }));
    CHECK(wait([&] { return part("play") && part("play")->mapRectToScene(part("play")->boundingRect()).bottom() < 385; }));
    QTest::qWait(100);  // the card is new: its rows get their places with the next frame
    std::puts("PASS WR-08 the head opens the card, the cross closes it");

    // ---- A call: pending until its answer, and only the state changes what is shown.
    CHECK(press("play") && host.seen.contains("play groove-salad"));
    QTest::qWait(200);
    CHECK(says("line", "ask for a station") && !part("play")->isEnabled());
    clickAt(part("play"));
    QTest::qWait(100);
    CHECK(host.seen.count("play groove-salad") == 1);
    host.tell(2, radio("starting", "groove-salad", "SomaFM Groove Salad"));
    CHECK(says("line", "… SomaFM Groove Salad") && !part("play")->isEnabled());
    host.answer("play", done());
    CHECK(wait([&] { return part("play")->isEnabled(); }));
    shot("card-starting");
    host.tell(3, radio("playing", "groove-salad", "SomaFM Groove Salad"));
    CHECK(says("line", "SomaFM Groove Salad"));
    host.tell(2, radio("stopped"));  // an older one, late
    QTest::qWait(50);
    CHECK(says("line", "SomaFM Groove Salad"));
    shot("card-playing");
    std::puts("PASS WR-02 a press is pending until the radio's answer, sent once, never shown as done before it");

    // ---- What the person can tell apart.
    QSet<QString> lines{"ask for a station", "… SomaFM Groove Salad", "SomaFM Groove Salad"};
    host.tell(4, radio("paused", "groove-salad", "SomaFM Groove Salad"));
    CHECK(says("line", "Paused by the car · SomaFM Groove Salad"));
    CHECK(part("play")->property("icon") == "pause");  // it still has its turn: the button gives it up
    lines << part("line")->property("text").toString();
    shot("card-paused");
    // It waits: with the cause that the audio service told, or with none.
    auto waits = radio("waiting", "groove-salad", "SomaFM Groove Salad");
    waits["waits"] = "otherSound";
    host.tell(5, waits);
    CHECK(says("line", "Waiting for another sound · SomaFM Groove Salad"));
    lines << part("line")->property("text").toString();
    waits["waits"] = "carsSound";
    host.tell(6, waits);
    CHECK(says("line", "Waiting for the car's sound · SomaFM Groove Salad"));
    lines << part("line")->property("text").toString();
    waits["waits"] = "turn";
    host.tell(7, waits);
    CHECK(says("line", "… SomaFM Groove Salad"));
    host.list = stations(true);
    const char* silent = "No sound from SomaFM Secret Agent · choose another";
    host.tell(8, radio("stopped", "", "", "noSound", "SomaFM Secret Agent"));
    CHECK(says("line", silent));
    lines << part("line")->property("text").toString();
    shot("card-failed");
    int revision = 8;
    for (const char* problem : {"didNotPlay", "stoppedAtOnce", "stoppedPlaying", "wentQuiet", "noOtherStation", "playerNotReachable", "playerNoAnswer",
                                "playerRefused", "otherSource", "audioNoAnswer", "audioGone", "turnRanOut", "noSuchStation", "nothingPlays", "unknown"}) {
        const auto before = part("line")->property("text").toString();
        host.tell(++revision, radio("stopped", "", "", problem, "SomaFM Secret Agent"));
        CHECK(wait([&] { return part("line")->property("text").toString() != before; }));
        lines << part("line")->property("text").toString();
    }
    CHECK(lines.size() == 22 && !lines.contains(""));  // each its own words
    host.tell(30, radio("tuning", "groove-salad", "SomaFM Groove Salad"));  // a word of a later radio
    CHECK(wait([&] { return part("line")->property("text").toString() == ""; }));
    std::puts("PASS WR-03 stopped, starting, playing, paused by the car, waiting and each failure say so");

    // ---- A refusal and a silence come from the answer; then the state has the word again.
    host.tell(31, radio("stopped"));
    CHECK(says("line", "ask for a station") && press("play"));
    host.answer("play", done("playerNotReachable"));
    CHECK(says("line", "The player is not there") && wait([&] { return part("play")->isEnabled(); }));
    host.tell(32, radio("playing", "drone-zone", "SomaFM Drone Zone"));
    CHECK(says("line", "SomaFM Drone Zone"));
    // the refusal ends with the state it was about
    CHECK(press("next"));
    host.link->answered(host.open.at("next"), false, {});
    CHECK(says("line", "The radio did not answer"));
    CHECK(part("play")->isEnabled());
    CHECK(wait([&] { return part("line")->property("text") == "SomaFM Drone Zone"; }, 6000));  // said for a while, and it still plays
    CHECK(press("next") && says("line", "SomaFM Drone Zone"));  // nobody answers at all: Core's own bound
    CHECK(wait([&] { return part("line")->property("text") == "The radio did not answer"; }, 7000) && part("next")->isEnabled());
    std::puts("PASS WR-04 a refused call says why; an unanswered one gives the buttons back");

    // ---- The station before, once there was one.
    CHECK(!part("previous")->isEnabled());
    host.tell(33, radio("playing", "drone-zone", "SomaFM Drone Zone", "", "", "groove-salad"));
    const auto plays = host.seen.count("play groove-salad");
    CHECK(press("previous") && host.seen.count("play groove-salad") == plays + 1);
    QTest::qWait(50);
    CHECK(part("previous")->property("busy").toBool() && !part("play")->property("busy").toBool() && !part("next")->isEnabled());
    host.answer("play", done());
    CHECK(wait([&] { return part("previous")->isEnabled(); }));
    std::puts("PASS WR-09 previous plays the station heard before, and is off while there is none");

    // ---- Full: the stations.
    CHECK(clickAt(shell.item("launcher.web-radio")) && wait([&] { return shell.host.active() == "web-radio.full"; }));
    view = shell.host.full();
    CHECK(says("line", "SomaFM Drone Zone"));
    CHECK(wait([&] { return part("station.swiss-jazz") != nullptr; }));
    CHECK(!part("station.drone-zone")->isEnabled());  // it plays already
    shot("panel-playing");
    CHECK(press("station.swiss-jazz") && host.seen.contains("play swiss-jazz"));
    host.tell(34, radio("starting", "swiss-jazz", "Radio <b>Swiss</b> Jazz"));
    host.answer("play", done());
    CHECK(says("line", "… Radio <b>Swiss</b> Jazz"));
    CHECK(part("line")->property("textFormat").toInt() == 0);  // Text.PlainText
    const auto nexts = host.seen.count("next");
    CHECK(press("next") && host.seen.count("next") == nexts + 1);
    host.tell(35, radio("starting", "radio-paradise", "Radio Paradise"));
    host.answer("next", done());
    CHECK(press("play") && host.seen.count("stop") == 1);  // it plays: the button stops
    host.tell(36, radio("stopped"));
    host.answer("stop", done());
    CHECK(says("line", "ask for a station"));
    // The next failure brings the list again, with the station that gave no sound.
    const auto reads = host.seen.count("list");
    host.tell(37, radio("stopped", "", "", "noSound", "SomaFM Secret Agent"));
    CHECK(wait([&] { return host.seen.count("list") > reads; }) && says("problem", silent));
    shot("panel-failed");
    std::puts("PASS WR-05 full: the stations, one chosen, next, stop; names are never markup");

    // ---- An answer that comes after the link was lost belongs to nobody any more.
    host.tell(38, radio("playing", "groove-salad", "SomaFM Groove Salad"));
    CHECK(says("line", "SomaFM Groove Salad") && press("next"));
    const auto old = host.open.at("next");
    host.link->reached(false);
    CHECK(says("line", "Not answering. This may be old."));
    host.link->reached(true);
    CHECK(says("line", "SomaFM Groove Salad") && press("next") && host.open.at("next") != old);
    host.link->answered(old, true, done("otherSource"));
    QTest::qWait(150);
    CHECK(says("line", "SomaFM Groove Salad") && !part("next")->isEnabled());  // the new press is still pending
    host.answer("next", done("noOtherStation"));
    CHECK(says("problem", "There is no other station that plays") && part("next")->isEnabled());
    std::puts("PASS WR-08 the late answer to a press before the link was lost does not touch the new one");

    // ---- The radio's process goes while it plays: old, not stopped. It comes back.
    host.tell(39, radio("playing", "groove-salad", "SomaFM Groove Salad"));
    CHECK(says("line", "SomaFM Groove Salad"));
    host.link->reached(false);
    CHECK(says("line", "Not answering. This may be old."));
    CHECK(!part("play")->isEnabled() && !part("next")->isEnabled() && !part("station.swiss-jazz")->isEnabled());
    shot("panel-away");
    // Another start: shown when it was read, and has attached.
    const auto again = radio("playing", "radio-paradise", "Radio Paradise");
    host.link->told("b", 1, again, true);
    host.link->reached(true);
    QTest::qWait(150);
    CHECK(says("line", "Not answering. This may be old.") && !part("play")->isEnabled());
    host.attached(1, "b", {});
    CHECK(says("line", "Radio Paradise") && wait([&] { return part("play")->isEnabled(); }));
    host.link->told("a", 99, radio("stopped"), false);  // the last word of the one that is gone
    QTest::qWait(100);
    CHECK(says("line", "Radio Paradise") && part("play")->isEnabled());
    std::puts("PASS WR-06 its process away: the last state, said to be old; back with a new start, once it has attached");

    // ---- Its open card, docked: it stays while the radio plays or is away, and goes when it stops.
    const auto docked = [&] { return shell.host.stack().size() == 1 && !shell.host.stack()[0].toMap()["up"].toBool(); };
    CHECK(clickAt(shell.item("launcher.home")) && wait([&] { return shell.host.mode() == "home" && docked(); }));
    host.link->reached(false);
    QTest::qWait(150);
    CHECK(docked());
    host.link->reached(true);
    host.link->told("b", 2, radio("paused", "radio-paradise", "Radio Paradise"), false);
    QTest::qWait(150);
    CHECK(docked());
    host.link->told("b", 3, radio("stopped"), false);
    CHECK(wait([&] { return shell.host.stack().isEmpty(); }));
    // Away for good: the supervisor has given its process up.
    host.link->told("b", 4, radio("playing", "radio-paradise", "Radio Paradise"), false);
    CHECK(clickAt(shell.item("launcher.web-radio")) && wait([&] { return shell.host.active() == "web-radio.full"; }));
    CHECK(clickAt(shell.item("launcher.home")) && wait([&] { return shell.host.mode() == "home" && docked(); }));
    host.link->reached(false);
    QTest::qWait(150);
    CHECK(docked());
    host.processes({{1, {true, 5, false}}});
    CHECK(wait([&] { return shell.host.stack().isEmpty(); }));
    host.processes({});
    host.link->reached(true);
    std::puts("PASS WR-09 its docked card stays as long as the radio goes on, and goes with it");

    // ---- A plugin plays and its view is broken: what the person can still do.
    Client player(audio.socket, "broken");
    CHECK(player.next()["event"] == "Hello" && player.reason({{"op", "RegisterStream"}, {"stream", "mpd"}}) == "None");
    audio.tell("play mpd.service");
    CHECK(player.ask({{"op", "RequestFocus"}, {"stream", "mpd"}, {"mode", "GAIN"}})["state"] == "Pending");
    CHECK(audio.heard("mpd.service", 1));
    auto status = [&] { return shell.host.status(); };
    CHECK(shell.item("launcher.broken")->isVisible() && clickAt(shell.item("launcher.broken")));
    CHECK(wait([&] { return status().contains("broken"); }));
    CHECK(wait([&] { return shell.item("launcher.broken")->property("text") == "Broken: failed"; }));
    CHECK(shell.item("launcher.web-radio")->property("text") == "Radio");
    CHECK(shell.core.state("broken") == ivx::Registry::State::Failed && shell.host.active() != "broken.full");
    shot("broken-view");
    CHECK(audio.heard("mpd.service", 1));  // the view's failure is not the sound's
    auto volume = [&](double gain) { return wait([&] { return std::abs(shell.audio.baseGain() - gain) < 0.001; }); };
    CHECK(volume(0.5) && (shell.audio.stepVolume(-1), volume(0.45)));
    CHECK((shell.audio.setMute(true), wait([&] { return shell.audio.muted(); })));
    std::puts("PASS WR-07 a playing plugin with a broken view: the launcher says it failed, volume and mute work");
    return 0;
}
