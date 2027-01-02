// The web radio, beside a second plugin and with a stand-in for mpd: what the general check
// (../plugin_check.cpp) does not know of it.
#include "Rig.h"
#include "FakeMpd.h"
#include "Server.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    const auto& root = rig.root;
    auto& radio = rig.plugin("web-radio");
    const auto wait = [](auto condition, int ms = 5000) { return Rig::wait(condition, ms); };
    // Two that Core must not take: the radio's id once more, and the radio's library under another name.
    for (const char* name : {"z-twin", "thief"}) {
        const QString dir = root + "/plugins/" + name, view = radio.manifest.library;
        const auto to = dir + "/view/" + QFileInfo(QFileInfo(view).path()).dir().dirName() + "/1.0.0";
        CHECK(QDir().mkpath(to) && QFile::copy(view, to + "/" + QFileInfo(view).fileName()));
        CHECK(write(dir + "/plugin.yaml", QByteArray("name: ") + name + "\nid: " + (*name == 'z' ? "1" : "9") +
                    "\nversion: 1.0.0\ntargets: [ivx]\nneeds: [ivx-view/2]\nview:\n  title: Other\n  library: libWebRadioView.so\n"
                    "  qml: Other.View\n  presentations: [{id: full, kind: full}]\n"));
    }

    const QString played = root + "/run/web-radio/goes-on";
    FakeMpd mpd((root + "/mpd").toStdString());
    mpd.playing = true;  // from before: nobody is in charge of it
    radio.env["IVX_MPD_SOCKET"] = root + "/mpd";
    // A stand-in for the directory of stations: of a codec the stand-in for the player says it has.
    std::atomic<bool> directory = true;
    std::mutex lock;
    std::string asked;
    ivx::net::Server server([&](const std::string& request) {
        const std::lock_guard held(lock);
        asked = request;
        const std::string one = R"({"stationuuid": "00000000-0000-0000-0000-00000000000%", "codec": "OGG", "name": "Blue Wave %", "url_resolved": "http://wave.example/%", "tags": "surf"})";
        std::string all;
        for (const char* n : {"1", "2"}) {
            auto s = one;
            for (size_t at; (at = s.find('%')) != s.npos;) s.replace(at, 1, n);
            all += (all.empty() ? "[" : ", ") + s;
        }
        return directory ? ivx::net::reply("200 OK", "", all + "]") : ivx::net::reply("503 Busy", "", "");
    });
    radio.env["IVX_RADIO_DIRECTORY"] = QString::fromStdString("http://" + server.host());
    CHECK(rig.startAudio());
    auto& audio = *rig.audio;
    audio.tell("play mpd.service");
    CHECK(rig.start() && wait([&] { return !mpd.playing; }));
    std::puts("PASS NP-01 both plugins start; the radio's first act is to stop what still plays");

    auto& core = rig.core;
    CHECK(core->seen.contains("z-twin: id 1 is already web-radio's\n") && core->seen.contains("thief: view.library belongs to another plugin\n"));
    CHECK(core->ask("show web-radio card") == "ok" && core->ask("show counter full") == "ok");
    CHECK(core->says("web-radio", "web-radio.line", "ask for a station"));
    CHECK(core->says("counter", "counter.title", "0"));
    CHECK(core->see("web-radio")["revision"] == 1);
    std::puts("PASS NP-02 both attach, and each view shows its own plugin's state; an id taken twice and another's library are refused");

    const auto goesOn = [&] { return core->see("web-radio")["state"].toObject()["active"].toBool(); };
    CHECK(!goesOn());
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.line", "SomaFM Groove Salad") && goesOn());
    CHECK(mpd.playing && audio.heard("mpd.service", 1));
    CHECK(core->press("web-radio", "web-radio.next") && wait([&] { return mpd.heard().find("drone") != std::string::npos; }));
    CHECK(core->says("web-radio", "web-radio.line", "SomaFM Drone Zone"));
    audio.tell("call 60000");  // the turn is the radio's: so it is what the car takes away
    CHECK(core->says("web-radio", "web-radio.line", "Paused by the car · SomaFM Drone Zone") && !mpd.playing && goesOn());
    audio.tell("end");
    CHECK(core->says("web-radio", "web-radio.line", "SomaFM Drone Zone") && mpd.playing && audio.heard("mpd.service", 1));
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.line", "ask for a station") && !mpd.playing && !goesOn());
    std::puts("PASS NP-03 play, next and stop from the view; the sound and its turn are the radio's");

    // Nina speaks: lowered, and no loss. Then "Stop.", said to her: nothing plays, so no other source has the sound.
    const auto shown = [&] { return core->see("web-radio")["state"].toObject(); };
    const auto pressed = shown();
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.line", "SomaFM Drone Zone") && audio.heard("mpd.service", 1));
    audio.tell("prompt 60000");
    CHECK(audio.heard("mpd.service", 0.25));
    QTest::qWait(500);
    CHECK(shown()["state"] == "playing" && mpd.playing && core->says("web-radio", "web-radio.line", "SomaFM Drone Zone"));
    audio.tell("end");
    CHECK(audio.heard("mpd.service", 1));
    audio.tell("endmedia");
    CHECK(wait([&] { return shown()["state"] == "stopped"; }) && !mpd.playing && shown()["problem"] == pressed["problem"]);
    CHECK(core->says("web-radio", "web-radio.line", "ask for a station") && !goesOn() && !QFile::exists(played));
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.line", "SomaFM Drone Zone") && mpd.playing);
    audio.tell("take");
    CHECK(core->says("web-radio", "web-radio.line", "Another source has the sound") && !mpd.playing);
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.line", "SomaFM Drone Zone") && mpd.playing);
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.line", "ask for a station") && !mpd.playing);
    std::puts("PASS NP-17 stopped through Nina it is stopped as by a press; another source is named when one takes the sound, and not when she speaks");

    const auto before = core->see("web-radio");
    CHECK(core->press("counter", "counter.play") && core->says("counter", "counter.title", "1"));
    CHECK(core->press("counter", "counter.play") && core->says("counter", "counter.title", "2"));
    CHECK(core->see("web-radio") == before && core->see("counter")["state"].toObject() == (QJsonObject{{"count", 2}, {"active", false}, {"link", ""}}));
    std::puts("PASS NP-04 two plugins side by side: neither view has the other's messages");

    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.line", "SomaFM Drone Zone"));
    const int old = Rig::pid(radio);
    const auto anew = [&](int before) { return wait([&] { return Rig::pid(radio) && Rig::pid(radio) != before; }, 15000); };
    // By another process than before: the player is told the station once more.
    const auto again = [&] {
        return wait([&] { return mpd.heard().find("drone") != std::string::npos; }) && wait([&] { return core->see("web-radio")["available"].toBool(); }) &&
               core->says("web-radio", "web-radio.line", "SomaFM Drone Zone") &&
               mpd.playing && audio.heard("mpd.service", 1);
    };
    mpd.forget();
    CHECK(old && ::kill(old, SIGKILL) == 0 && anew(old) && again());
    CHECK(core->see("counter")["available"].toBool());
    // Stopped by the person: a crash changes nothing of that.
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.line", "ask for a station") && !QFile::exists(played));
    const int quiet = Rig::pid(radio);
    CHECK(quiet && ::kill(quiet, SIGKILL) == 0 && anew(quiet));
    CHECK(wait([&] { const auto s = core->see("web-radio"); return s["available"].toBool() && s["revision"] == 1; }));
    QTest::qWait(1500);
    CHECK(core->says("web-radio", "web-radio.line", "ask for a station") && !mpd.playing && core->see("web-radio")["revision"] == 1);
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.line", "SomaFM Drone Zone"));
    std::puts("PASS NP-05 the radio is killed: what played plays again by itself, and what was stopped stays so");

    const int playing = Rig::pid(radio);
    core->kill();
    QTest::qWait(1500);
    CHECK(mpd.playing && Rig::pid(radio) == playing && audio.heard("mpd.service", 1));
    CHECK(rig.startCore());
    CHECK(core->ask("show web-radio card") == "ok" && core->ask("show counter full") == "ok");
    CHECK(core->says("web-radio", "web-radio.line", "SomaFM Drone Zone"));
    CHECK(core->says("counter", "counter.title", "2"));
    std::puts("PASS NP-06 IVI Core is killed: the radio plays on, and the new Core shows it");

    const auto state = [&] { return core->see("web-radio")["state"].toObject(); };
    CHECK(core->ask(R"(call web-radio like {"station": "swiss-jazz", "on": true})").contains("true") && wait([&] { return state()["liked"].toArray() == QJsonArray{"swiss-jazz"}; }));
    CHECK(state()["lately"].toArray() == (QJsonArray{"drone-zone", "groove-salad"}));
    const int liked = Rig::pid(radio);
    mpd.forget();
    CHECK(liked && ::kill(liked, SIGKILL) == 0 && anew(liked) && again());
    CHECK(wait([&] { return state()["liked"].toArray() == QJsonArray{"swiss-jazz"} && state()["lately"].toArray() == (QJsonArray{"drone-zone", "groove-salad"}); }));
    std::puts("PASS NP-10 a like and the stations heard last are there again in the next process");

    // Opened, it is a page: Live's card over the same radio.
    const auto page = [&](const QString& js, const QString& want) {
        const bool so = wait([&] { return core->ask("page web-radio " + js) == want; }, 15000);
        if (!so) qCritical() << js << core->ask("page web-radio " + js);
        return so;
    };
    const QString card = "document.querySelector('nina-domain-card')?.shadowRoot.";  // not there yet: waited for, not thrown
    CHECK(core->ask("close web-radio") == "gone" && core->ask("show web-radio full") == "ok");
    CHECK(page(card + "textContent.includes('Radio Swiss Jazz')", "true") && core->ask("size web-radio 940 323") == "ok");
    QTest::qWait(1500);
    CHECK(core->ask("grab web-radio radio-page") == "ok");
    // As in Live the picture is seen behind the card: IVI Core's, so nothing of the card's own lies over it.
    CHECK(page("getComputedStyle(" + card + "querySelector('ha-card')).backgroundColor", "rgba(0, 0, 0, 0)") && page("getComputedStyle(" + card + "querySelector('.bg')).display", "none"));
    CHECK(core->ask("tall web-radio web-radio.scene.0").toDouble() > 323);
    std::puts("PASS NP-15 the opened radio lets its picture through");
    CHECK(page("getComputedStyle(" + card + "querySelector('.title')).fontFamily", "\"Roboto Flex\", sans-serif"));
    CHECK(page("[...document.fonts].map(f => f.family + f.status).join()", "Roboto Flexloaded,Robotoloaded"));
    // Loaded is not drawn: a number is as wide as the next in it, and no word is as wide as in the font that it would have been.
    CHECK(page("(() => { const c = document.createElement('canvas').getContext('2d'), w = (f, t) => { c.font = f; return c.measureText(t).width }; const f = '500 20px \"Roboto Flex\"'; "
               "return w(f, '1111') === w(f, '8888') && w(f, 'Radio') !== w('500 20px sans-serif', 'Radio') })()", "true"));
    std::puts("PASS NP-16 the page is drawn in the car's typeface");
    // A finger on what has this label, or this text.
    const auto finger = [&](const QString& what) {
        QString at;
        wait([&] {  // the card and what is pressed are drawn after the state says them: neither may be there yet
            at = core->ask("page web-radio (e => { if (!e || e.disabled) return ''; const r = e.getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2].join(' ') })"
                           "([...(document.querySelector('nina-domain-card')?.shadowRoot?.querySelectorAll('button, input, .item, li, div') ?? [])].filter(e => e.offsetParent && "
                           "((e.getAttribute('aria-label') || e.title) === '" + what + "' || e.textContent.trim().startsWith('" + what + "'))).pop())");
            return at.contains(' ');
        }, 15000);
        if (!at.contains(' ')) qCritical() << what << at;
        return at.contains(' ') && core->ask("touch web-radio " + at) == "ok";
    };
    const auto plays = [&](const char* station) { return wait([&] { return state()["station"] == station && state()["state"] == "playing"; }) && mpd.playing; };
    CHECK(finger("Radio Paradise") && plays("radio-paradise") && finger("The station before") && plays("drone-zone"));
    CHECK(finger("Keep Radio Paradise as a favourite") && wait([&] { return state()["liked"].toArray() == (QJsonArray{"swiss-jazz", "radio-paradise"}); }));
    CHECK(plays("drone-zone"));  // the star is not its tile
    CHECK(core->ask("parked yes") == "ok" && page("ivx.typing", "true") && finger("Find a station by its name") && core->ask("type swiss") == "ok");
    CHECK(finger("Find") && plays("swiss-jazz") && finger("Radio Paradise") && plays("radio-paradise"));
    CHECK(finger("The station before") && plays("swiss-jazz") && finger("SomaFM Dro") && plays("drone-zone") && core->ask("parked no") == "ok");
    // A film takes the sound: the radio stops, and no fault of the station's is said for that.
    audio.tell("take");
    CHECK(wait([&] { return state()["state"] == "stopped" && state()["problem"] == "otherSource"; }) && page("ivx.state.problem", "otherSource"));
    CHECK(page(card + "querySelector('.rwarn') === null", "true") && page(card + "textContent.includes('No sound from')", "false"));
    CHECK(finger("SomaFM Dro") && plays("drone-zone"));
    std::puts("PASS NP-11 opened, it is Live's card, by a finger: a station, the one before, a star, and one found by its name");
    CHECK(server.calls == 1);  // "swiss" is one of its own, and still the directory was asked
    const auto look = [&](const char* name) {
        return finger("Find a station by its name") && page("(e => (e.value = '', e.focus(), e.value))(" + card + "querySelector('input'))", "") &&
               core->ask(QString("type ") + name) == "ok" && finger("Find");
    };
    CHECK(core->ask("parked yes") == "ok" && page("ivx.typing", "true") && look("wave") && page(card + "textContent.includes('Blue Wave 2')", "true"));
    {
        const std::lock_guard held(lock);
        CHECK(asked.rfind("GET /json/stations/search?name=wave&", 0) == 0 && asked.find("ivx-radio/0.1") != asked.npos && asked.find("Cookie") == asked.npos);
    }
    QTest::qWait(500);
    CHECK(core->ask("grab web-radio radio-found") == "ok" && mpd.heard().find("wave.example") == std::string::npos);
    // Enter is the end of typing: the on-screen keyboard follows the focus, and would come back over what was found.
    const auto enter = [&](const char* name) {
        return finger("Find a station by its name") && page("(e => (e.value = '', e.focus(), e.value))(" + card + "querySelector('input'))", "") &&
               core->ask(QString("type ") + name) == "ok" && page("(" + card + "querySelector('form').requestSubmit(), 'sent')", "sent");
    };
    const auto left = [&] { return page(card + "querySelector('form button').textContent", "Find") && page(card + "activeElement === null", "true"); };
    CHECK(enter("wave") && page(card + "textContent.includes('Blue Wave 2')", "true"));
    QTest::qWait(500);
    CHECK(left() && page(card + "querySelector('input').value", "wave"));
    CHECK(enter("zzzz") && page(card + "querySelector('form button').title.includes('zzzz')", "true") && left());
    CHECK(look("wave") && page(card + "textContent.includes('Blue Wave 2')", "true") && left() && finger("Find a station by its name") && page(card + "activeElement?.type", "search"));
    CHECK(finger("Blue Wave 2") && wait([&] { return state()["name"] == "Blue Wave 2" && state()["state"] == "playing"; }) && mpd.heard().find("http://wave.example/2") != std::string::npos);
    const QString wave = state()["station"].toString();
    CHECK(finger("Keep Blue Wave 2 as a favourite") && wait([&] { return state()["liked"].toArray().contains(wave); }));
    // Asked for by its name, as Nina does: looked for and played, and the view's search shows nothing of it.
    const QJsonValue searched = state()["query"];
    CHECK(core->ask(R"(call web-radio play {"station": "blue wave"})").contains("true") &&
          wait([&] { return state()["name"] == "Blue Wave 1" && state()["state"] == "playing"; }) && mpd.heard().find("http://wave.example/1") != std::string::npos);
    CHECK(core->ask(R"(call web-radio play {"station": "zzzz"})").contains("true") &&
          wait([&] { return state()["problem"] == "noSuchStation"; }) && state()["state"] == "playing" && state()["about"] == "zzzz" &&
          state()["name"] == "Blue Wave 1" && mpd.playing && state()["query"] == searched);
    CHECK(core->ask(QString(R"(call web-radio play {"station": "%1"})").arg(wave)).contains("true") &&
          wait([&] { return state()["station"] == wave && state()["state"] == "playing"; }));
    std::puts("PASS NP-18 a station by its name: found and played; one not found is said, and what played goes on");
    // The next process has it, and its address, without asking anybody.
    const int found = Rig::pid(radio), calls = server.calls;
    mpd.forget();
    CHECK(::kill(found, SIGKILL) == 0 && anew(found) && wait([&] { return state()["name"] == "Blue Wave 2" && state()["state"] == "playing"; }, 15000));
    // Each on its own: once in a while one of them is not so after the restart (seen 1 run of 8 under load), and which is not known yet.
    CHECK(state()["liked"].toArray().contains(wave));
    CHECK(mpd.heard().find("http://wave.example/2") != std::string::npos);
    if (server.calls != calls) {
        const std::lock_guard held(lock);
        qCritical() << "the directory was asked anew:" << QString::fromStdString(asked.substr(0, asked.find("\r\n")));
    }
    CHECK(server.calls == calls);
    // Asked for by its name, as Nina does: looked for and played, and the view's search shows nothing of it.
    directory = false;
    // What is being typed stays, also when the radio changes meanwhile.
    CHECK(page(card + "querySelector('form button').textContent", "Find") && finger("Find a station by its name"));
    // The touch is on its way: a key sent before the input has the focus goes nowhere.
    CHECK(page(card + "activeElement?.type", "search") && core->ask("type s") == "ok" && page(card + "querySelector('input').value", "waves"));
    CHECK(core->ask(R"(call web-radio play {"station": "swiss-jazz"})").contains("true") && plays("swiss-jazz"));
    QTest::qWait(500);
    CHECK(core->ask("type x") == "ok" && page(card + "querySelector('input').value", "wavesx"));
    CHECK(finger("Find") && wait([&] { return state()["search"] == "offline"; }) && page(card + "querySelector('form button').title", "the directory of stations does not answer"));
    CHECK(core->ask("parked no") == "ok" && core->ask(R"(call web-radio play {"station": "drone-zone"})").contains("true") && plays("drone-zone"));
    std::puts("PASS NP-12 a station found by its name in the directory plays, is kept with a star, and is there after a restart; without the directory that is said");

    // In the left pane: nothing is cut at the sides, and a finger scrolls to what is below.
    CHECK(core->ask("show web-radio pane") == "ok");
    for (const char* size : {"480 400", "640 400", "960 400"}) {
        CHECK(core->ask(QString("size web-radio ") + size) == "ok" && page("document.querySelector('nina-domain-card') !== null", "true"));
        QTest::qWait(700);
        core->ask(QString("grab web-radio radio-pane-") + QString(size).section(' ', 0, 0));
        std::printf("the radio in a pane of %s: %s\n", size, qPrintable(core->ask("page web-radio [innerWidth, innerHeight, document.documentElement.scrollWidth, document.documentElement.scrollHeight].join()")));
        CHECK(core->ask("page web-radio document.documentElement.scrollWidth <= innerWidth") == "true");
    }
    // As with more stations than there is room for.
    core->ask("page web-radio (document.body.style.paddingBottom = '600px', 1)");
    CHECK(page("document.scrollingElement.scrollTop", "0") && core->ask("drag web-radio page 0 -150") == "ok" && page("document.scrollingElement.scrollTop > 50", "true"));
    // As it stands beside Home in the car: two stations to a row, a name whole on two lines at most, its star beside it; the words on the picture light.
    core->ask("page web-radio (document.body.style.paddingBottom = 0, 1)");
    CHECK(core->ask("size web-radio 455 400") == "ok" && page("(document.scrollingElement.scrollTop = 0, document.scrollingElement.scrollTop)", "0"));
    const QString tiles = "[...document.querySelector('nina-domain-card').shadowRoot.querySelectorAll('.st')]";
    CHECK(page(tiles + ".filter(s => s.offsetTop === " + tiles + "[0].offsetTop).length", "2"));
    CHECK(page(tiles + ".every(s => { const n = s.querySelector('.n'), r = document.createRange(); r.selectNodeContents(n); const w = r.getBoundingClientRect(), f = s.querySelector('.fav').getBoundingClientRect();"
                       " return n.scrollHeight <= n.clientHeight + 1 && w.right <= f.left })", "true"));
    for (const char* mode : {"day", "night"})
        CHECK(core->ask(QString("mode ") + mode) == "ok" && page("['.title', '.sub'].map(w => getComputedStyle(document.querySelector('nina-domain-card').shadowRoot.querySelector(w)).color).join()",
                                                                 "rgb(253, 246, 227),color(srgb 0.992157 0.964706 0.890196 / 0.82)") && core->ask(QString("grab web-radio radio-pane-455-") + mode) == "ok");
    std::puts("PASS NP-13 in the left pane it is whole in every size, and a finger scrolls it");

    const auto closed = core->ask("close web-radio");
    if (closed != "gone") qCritical() << closed;
    CHECK(closed == "gone" && mpd.playing && core->press("counter", "counter.play") && core->says("counter", "counter.title", "3"));
    CHECK(core->ask("show web-radio card") == "ok" && core->says("web-radio", "web-radio.line", "SomaFM Drone Zone"));
    std::puts("PASS NP-07 a view is unloaded and loaded again beside the other; the radio plays on");

    // It hangs: a frozen radio beats no more, and the supervisor sets another in its place.
    CHECK(::kill(Rig::pid(radio), SIGSTOP) == 0);
    mpd.forget();
    const int hung = Rig::pid(radio);
    CHECK(core->press("web-radio", "web-radio.next"));
    CHECK(anew(hung) && again());
    std::puts("PASS NP-08 the radio hangs: the supervisor starts it anew, and it plays again");

    // The car's sound starts anew under it (AUD-T24, AUD-T26): with the audio service the turn is gone, and the next one is asked.
    const int same = Rig::pid(radio);
    mpd.forget();
    audio.kill();
    CHECK(wait([&] { return state()["state"] == "waiting" && state()["station"] == "drone-zone"; }) && !mpd.playing);
    QTest::qWait(3000);
    CHECK(state()["state"] == "waiting" && state()["waits"] == "carsSound" && !mpd.playing && audio.start());
    audio.tell("play mpd.service");
    CHECK(wait([&] { return state()["state"] == "playing"; }, 10000) && again() && Rig::pid(radio) == same);
    // Its player's stream ends (AUD-T25).
    mpd.forget();
    mpd.playing = false;
    CHECK(wait([&] { return state()["state"] == "starting"; }) && again() && wait([&] { return state()["state"] == "playing"; }));
    // Under a call the service goes: no radio over it.
    audio.tell("call 60000");
    CHECK(wait([&] { return state()["state"] == "paused"; }));
    audio.kill();
    CHECK(wait([&] { return state()["state"] == "stopped" && state()["problem"] == "audioGone"; }) && audio.start());
    audio.tell("play mpd.service");
    QTest::qWait(4000);
    CHECK(state()["state"] == "stopped" && !mpd.playing);
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.line", "SomaFM Drone Zone") && audio.heard("mpd.service", 1));
    std::puts("PASS NP-14 the audio service is killed, or the stream ends: the radio comes back by itself, but not over a call");

    CHECK(QFile::exists(played) && rig.supervisor->end() && !QFile::exists(played));
    std::puts("PASS NP-09 an orderly end leaves nothing to play at the next start");
    return 0;
}
