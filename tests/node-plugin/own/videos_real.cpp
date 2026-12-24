// The real YouTube player with the plugin's own film, by hand: it needs the network. `SECONDS_OF_FILM` (120) of the film are played,
// and each ten seconds say how far it is and what the player's process has. PROXY=HOST:PORT where the test's namespace has no
// network of its own.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    if (const auto by = qgetenv("PROXY"); !by.isEmpty()) qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--proxy-server=" + by);
    if (!qEnvironmentVariableIsSet("IVX_PAGES_ADDRESS")) qputenv("IVX_PAGES_ADDRESS", "http://localhost:8770/");
    auto& mine = rig.plugin("videos");
    CHECK(rig.start() && rig.show(mine, "full"));
    const auto js = [&](const QString& what) { return rig.core->ask("page videos " + what); };
    js("(globalThis.info = {}, globalThis.wrong = [], addEventListener('message', e => { try { const d = JSON.parse(e.data);"
       " if (d.event === 'onError') wrong.push(JSON.stringify(d)); Object.assign(info, d.info) } catch {} }), 1)");
    CHECK(rig.core->ask("parked yes") == "ok" && Rig::wait([&] { return js("Object.keys(info).length > 3") == "true"; }, 40000));
    std::puts("PASS VR-01 the player is there and answers");
    rig.core->ask("grab videos youtube-before");
    // By a finger: the engine lets nothing sound that no person has begun.
    CHECK(rig.core->ask("touch videos " + js("(r => [r.x + r.width / 2, r.y + r.height / 2].join(' '))(document.querySelector('nina-video-card').shadowRoot"
                        ".querySelector('[data-f=play]').getBoundingClientRect())")) == "ok");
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
