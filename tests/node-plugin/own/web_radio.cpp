// The web radio, beside a second plugin and with a stand-in for mpd: what the general check
// (../plugin_check.cpp) does not know of it.
#include "Rig.h"
#include "FakeMpd.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    const auto& root = rig.root;
    auto& radio = rig.plugin("web-radio");
    const auto wait = [](auto condition, int ms = 5000) { return Rig::wait(condition, ms); };
    // Two that Core must not take: the radio's id once more, and the radio's library under another name.
    for (const char* name : {"z-twin", "thief"}) {
        const QString dir = root + "/plugins/" + name, view = radio.manifest.library;
        const auto to = dir + "/view/" + QFileInfo(view).dir().dirName();
        CHECK(QDir().mkpath(to) && QFile::copy(view, to + "/" + QFileInfo(view).fileName()));
        CHECK(write(dir + "/plugin.yaml", QByteArray("name: ") + name + "\nid: " + (*name == 'z' ? "1" : "9") +
                    "\ntargets: [ivx]\nneeds: [ivx-view/2]\nview:\n  title: Other\n  library: libWebRadioView.so\n"
                    "  qml: Other.View\n  presentations: [{id: full, kind: full}]\n"));
    }

    const QString played = root + "/run/web-radio/goes-on";
    FakeMpd mpd((root + "/mpd").toStdString());
    mpd.playing = true;  // from before: nobody is in charge of it
    radio.env["IVX_MPD_SOCKET"] = root + "/mpd";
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
    const QString card = "document.querySelector('nina-domain-card').shadowRoot.";
    CHECK(core->ask("close web-radio") == "gone" && core->ask("show web-radio full") == "ok");
    CHECK(page(card + "textContent.includes('Radio Swiss Jazz')", "true") && core->ask("size web-radio 890 323") == "ok");
    QTest::qWait(1500);
    CHECK(core->ask("grab web-radio radio-page") == "ok");
    // A finger on what has this label, or this text.
    const auto finger = [&](const QString& what) {
        const auto at = core->ask("page web-radio (e => { if (!e || e.disabled) return ''; const r = e.getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2].join(' ') })"
                                  "([..." + card + "querySelectorAll('button, input, .item, li, div')].filter(e => e.offsetParent && (e.getAttribute('aria-label') === '" + what +
                                  "' || e.textContent.trim().startsWith('" + what + "'))).pop())");
        if (at.isEmpty() || !at.contains(' ')) qCritical() << what << at;
        return at.contains(' ') && core->ask("touch web-radio " + at) == "ok";
    };
    const auto plays = [&](const char* station) { return wait([&] { return state()["station"] == station && state()["state"] == "playing"; }) && mpd.playing; };
    CHECK(finger("Radio Paradise") && plays("radio-paradise") && finger("The station before") && plays("drone-zone"));
    CHECK(finger("Keep Radio Paradise as a favourite") && wait([&] { return state()["liked"].toArray() == (QJsonArray{"swiss-jazz", "radio-paradise"}); }));
    CHECK(plays("drone-zone"));  // the star is not its tile
    CHECK(core->ask("parked yes") == "ok" && page("ivx.typing", "true") && finger("Find a station by its name") && core->ask("type swiss") == "ok");
    CHECK(finger("Find") && plays("swiss-jazz") && finger("Radio Paradise") && plays("radio-paradise"));
    CHECK(finger("The station before") && plays("swiss-jazz") && finger("SomaFM Dro") && plays("drone-zone") && core->ask("parked no") == "ok");
    std::puts("PASS NP-11 opened, it is Live's card, by a finger: a station, the one before, a star, and one found by its name");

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

    CHECK(QFile::exists(played) && rig.supervisor->end() && !QFile::exists(played));
    std::puts("PASS NP-09 an orderly end leaves nothing to play at the next start");
    return 0;
}
