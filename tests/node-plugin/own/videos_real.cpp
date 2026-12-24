// The real YouTube player with the plugin's own film, by hand: it needs the network. `SECONDS_OF_FILM` (120) of the film are played,
// and each ten seconds say how far it is and what the player's process has. PROXY=HOST:PORT where the test's namespace has no
// network of its own.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    if (const auto by = qgetenv("PROXY"); !by.isEmpty()) qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--disable-audio-output --proxy-server=" + by);
    CHECK(qEnvironmentVariableIsSet("IVX_PAGES_ADDRESS"));  // what YouTube is told: the owner's to say
    auto& mine = rig.plugin("videos");
    CHECK(rig.start() && rig.show(mine, "card"));
    const auto js = [&](const QString& what) { return rig.core->ask("page videos " + what); };
    // In its collapsed card, as on Home: the one button is IVI Core's, so no finger has touched the page.
    const auto listen = [&] {
        js("(globalThis.info = {}, globalThis.wrong = [], addEventListener('message', e => { try { const d = JSON.parse(e.data);"
           " if (d.event === 'onError') wrong.push(JSON.stringify(d)); (info.said ??= []).push(d.event + ':' + (d.info?.playerState ?? '')); Object.assign(info, d.info) } catch {} }), 1)");
    };
    const auto say = [&](const char* when) {
        std::printf("card, %s: state %s at %s of %s, muted %s, size %s, \"%s\" %s; line \"%s\"; own KiB", when, qPrintable(js("info.playerState")), qPrintable(js("info.currentTime")),
                    qPrintable(js("info.duration")), qPrintable(js("info.muted")), qPrintable(js("(r => r.width + ' x ' + r.height)(document.querySelector('nina-video-card').shadowRoot.querySelector('iframe').getBoundingClientRect())")),
                    qPrintable(js("info.videoData?.title")), qPrintable(js("wrong.join()")), qPrintable(rig.core->ask("text videos videos.line")));
        for (const auto& pid : Rig::renderers()) std::printf(" %.0f", Rig::run("/bin/sh", {"-c", "grep RssAnon /proc/" + pid + "/status | tr -dc 0-9"}).second.toDouble());
        std::puts("");
    };
    const auto is = [&](const char* state, int ms = 40000) { return Rig::wait([&] { return js("info.playerState") == state; }, ms); };
    const auto at_ = [&] { return js("info.currentTime ?? 0").toDouble(); };
    const auto rest = [](int ms) { Rig::wait([] { return false; }, ms); };
    CHECK(rig.core->ask("parked yes") == "ok" && rig.core->ask("size videos 441 270") == "ok");
    listen();
    CHECK(Rig::wait([&] { return rig.core->ask("press videos videos.act") == "ok"; }));
    const bool plays = is("1");
    rest(12000);
    say("begun by the button");
    std::printf("said: %s\n", qPrintable(js("info.said.slice(0, 40).join(' ')")));
    rig.core->ask("grab videos youtube-card");
    CHECK(plays && at_() > 5);
    CHECK(rig.core->ask("press videos videos.act") == "ok" && is("2", 5000));
    const double left = at_();
    rest(5000);
    say("put away");
    rig.core->ask("grab videos youtube-card-away");
    CHECK(rig.core->ask("press videos videos.act") == "ok" && is("1", 10000));
    rest(1000);
    say("on again");
    CHECK(at_() >= left - 1 && at_() < left + 6);
    // A finger on the player itself.
    CHECK(rig.core->ask("touch videos 214 100") == "ok");
    rest(3000);
    say("a finger on the player");
    rig.core->ask("grab videos youtube-card-touched");
    CHECK(rig.core->ask("touch videos 214 100") == "ok");
    rest(3000);
    say("and once more");
    std::puts("PASS VR-00 in the collapsed card it plays, is put away, and goes on where it was");

    // Opened, back on Home, in the left pane: the same page moves, and the film goes on in it.
    CHECK(is("1", 5000));
    for (const char* kind : {"full", "card", "pane", "card", "full"}) {
        const double before = at_();
        CHECK(rig.core->ask(QString("move videos %1 60").arg(kind)) == "ok" && rig.core->ask(QString(kind) == "card" ? "size videos 441 270" : QString(kind) == "pane" ? "size videos 455 400" : "size videos 892 322") == "ok");
        rest(6000);
        const double went = at_() - before;
        std::printf("to %s: from %.1f on by %.1f s in 6\n", kind, before, went);
        say(kind);
        rig.core->ask(QString("grab videos youtube-moved-%1").arg(kind));
        CHECK(js("info.playerState") == "1" && js("info.muted") == "false" && went > 4 && went < 8);
    }
    std::puts("PASS VR-01 moved between the card, the panel and the pane it plays on");
    const int seconds = qEnvironmentVariableIsSet("SECONDS_OF_FILM") ? qEnvironmentVariableIntValue("SECONDS_OF_FILM") : 120;
    double at = 0, most = 0, played = 0;
    for (int i = 0; i <= seconds / 10; ++i) {
        const auto now = js("info.currentTime ?? 0").toDouble();
        if (now > at) played += now - at;
        at = now;
        std::printf("%3d s: state %s at %.1f of %s, muted %s, %s, size %s, \"%s\" %s; line \"%s\"; own KiB", i * 10, qPrintable(js("info.playerState")), now,
                    qPrintable(js("info.duration")), qPrintable(js("info.muted")), qPrintable(js("info.playbackQuality")), qPrintable(js("JSON.stringify(info.size ?? '')")), qPrintable(js("info.videoData?.title")),
                    qPrintable(js("wrong.join()")), qPrintable(rig.core->ask("text videos videos.line")));
        for (const auto& pid : Rig::renderers()) {
            const auto has = Rig::run("/bin/sh", {"-c", "grep RssAnon /proc/" + pid + "/status | tr -dc 0-9"}).second.toDouble();
            most = std::max(most, has);
            std::printf(" %.0f", has);
        }
        std::puts("");
        if (i == 1 || i == 6) rig.core->ask(QString("grab videos youtube-%1").arg(i * 10));
        Rig::wait([] { return false; }, 10000);
    }
    std::printf("played %.0f s of %d, the largest process had %.0f MiB of its own\n", played, seconds, most / 1024);
    CHECK(js("wrong.length") == "0" && played > seconds * 0.8);
    std::puts("PASS VR-02 the film plays");
    CHECK(rig.supervisor->end());
    return 0;
}
