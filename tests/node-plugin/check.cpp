// Plugins that are nodes, whole: Theia's supervisor with the web radio's process and a
// second plugin's, the audio service, IVI Core with both views, and a stand-in for mpd.
// Every one is a process of its own, and is killed here.
//   check SUPERVISOR AUDIOD-FIXTURE CORE-HOST RADIO RADIO-VIEW RADIO-CONFIG RADIO-YAML COUNTER COUNTER-VIEW COUNTER-YAML
// At the product's addresses, so only in a network namespace of its own.
#include "Processes.h"
#include "FakeMpd.h"
#include <QCoreApplication>
#include <cstdio>

namespace {

bool place(const QString& root, const QString& name, const QString& yaml, const QString& view) {  // its view may be another's
#if defined(__aarch64__)
    const QString dir = root + "/plugins/" + name + "/view/aarch64";
#else
    const QString dir = root + "/plugins/" + name + "/view/x86_64";
#endif
    return QDir().mkpath(dir) && QFile::copy(yaml, root + "/plugins/" + name + "/plugin.yaml") &&
           QFile::copy(view, dir + "/" + QFileInfo(view).fileName());
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    CHECK(argc == 11);
    const QString root = qEnvironmentVariable("RUN");
    const auto real = [&](int i) { return QFileInfo(argv[i]).canonicalFilePath(); };
    const auto radio = real(4), counter = real(8);
    const auto wait = [](auto condition, int ms = 5000) { return QTest::qWaitFor(condition, ms); };
    CHECK(place(root, "web-radio", argv[7], argv[5]) && place(root, "counter", argv[10], argv[9]));
    // Two that Core must not take: the radio's id once more, and the radio's library under another name.
    CHECK(write(root + "/z-twin.yaml", "name: z-twin\nid: 1\ntargets: [ivx]\nneeds: [ivx-view/2]\nview:\n  title: Twin\n  library: libWebRadioView.so\n"
                                       "  qml: Twin.View\n  presentations: [{id: full, kind: full}]\n"));
    CHECK(place(root, "z-twin", root + "/z-twin.yaml", argv[5]));
    CHECK(write(root + "/thief.yaml", "name: thief\nid: 9\ntargets: [ivx]\nneeds: [ivx-view/2]\nview:\n  title: Thief\n  library: libWebRadioView.so\n"
                                      "  qml: Thief.View\n  presentations: [{id: full, kind: full}]\n"));
    CHECK(place(root, "thief", root + "/thief.yaml", argv[5]));
    CHECK(write(root + "/services/mpd.yaml", "name: mpd\nunit: mpd.service\nsocket: unix:///run/mpd/socket\naudio: {role: Music}\n"));

    const QString played = root + "/run/played";
    FakeMpd mpd((root + "/mpd").toStdString());
    mpd.playing = true;  // from before: nobody is in charge of it
    Service audio(argv[2], root, {"--node"});
    CHECK(audio.start());
    audio.tell("play mpd.service");

    auto manifest = tree("root", {tree("plugins", {
        worker("web_radio", {radio}, {{"THEIA_CONFIG", real(6)}, {"IVX_MPD_SOCKET", root + "/mpd"}, {"IVX_RADIO_PLAYED", played}}),
        worker("counter", {counter}, {})})});
    manifest["machine"] = "m";
    CHECK(write(root + "/executor.json", QJsonDocument(manifest).toJson()));
    Supervisor supervisor(argv[1], root);
    CHECK(wait([&] { return pidOf(radio) && pidOf(counter); }, 10000));
    CHECK(wait([&] { return !mpd.playing; }));
    QFile limits(QString("/proc/%1/limits").arg(pidOf(radio)));
    CHECK(limits.open(QIODevice::ReadOnly) && limits.readAll().simplified().contains("Max address space 1073741824"));
    std::puts("PASS NP-01 the supervisor starts both plugins; the radio's first act is to stop what still plays");

    auto core = std::make_unique<Core>(argv[3], root);
    CHECK(core->seen.contains("z-twin: id 1 is already web-radio's\n") && core->seen.contains("thief: view.library belongs to another plugin\n"));
    CHECK(core->ask("show web-radio full") == "ok" && core->ask("show counter full") == "ok");
    CHECK(core->says("web-radio", "web-radio.status", "Stopped") && core->says("web-radio", "web-radio.title", "SomaFM Groove Salad"));
    CHECK(core->says("counter", "counter.title", "0"));
    CHECK(core->see("web-radio")["revision"] == 1);
    std::puts("PASS NP-02 both attach, and each view shows its own plugin's state; an id taken twice and another's library are refused");

    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.status", "Playing"));
    CHECK(mpd.playing && audio.heard("mpd.service", 1));
    CHECK(core->press("web-radio", "web-radio.next") && wait([&] { return mpd.heard().find("drone") != std::string::npos; }));
    CHECK(core->says("web-radio", "web-radio.title", "SomaFM Drone Zone") && core->says("web-radio", "web-radio.status", "Playing"));
    audio.tell("call 60000");  // the turn is the radio's: so it is what the car takes away
    CHECK(core->says("web-radio", "web-radio.status", "Paused by the car. It goes on by itself.") && !mpd.playing);
    audio.tell("end");
    CHECK(core->says("web-radio", "web-radio.status", "Playing") && mpd.playing && audio.heard("mpd.service", 1));
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.status", "Stopped") && !mpd.playing);
    std::puts("PASS NP-03 play, next and stop from the view; the sound and its turn are the radio's");

    const auto before = core->see("web-radio");
    CHECK(core->press("counter", "counter.play") && core->says("counter", "counter.title", "1"));
    CHECK(core->press("counter", "counter.play") && core->says("counter", "counter.title", "2"));
    CHECK(core->see("web-radio") == before && core->see("counter")["state"].toObject() == (QJsonObject{{"count", 2}}));
    std::puts("PASS NP-04 two plugins side by side: neither view has the other's messages");

    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.status", "Playing"));
    const int old = pidOf(radio);
    const auto anew = [&](int before) { return wait([&] { return pidOf(radio) && pidOf(radio) != before; }, 15000); };
    // By another process than before: the player is told the station once more.
    const auto again = [&] {
        return wait([&] { return mpd.heard().find("drone") != std::string::npos; }) && wait([&] { return core->see("web-radio")["available"].toBool(); }) &&
               core->says("web-radio", "web-radio.status", "Playing") && core->says("web-radio", "web-radio.title", "SomaFM Drone Zone") &&
               mpd.playing && audio.heard("mpd.service", 1);
    };
    mpd.forget();
    CHECK(old && ::kill(old, SIGKILL) == 0 && anew(old) && again());
    CHECK(core->see("counter")["available"].toBool());
    // Stopped by the person: a crash changes nothing of that.
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.status", "Stopped") && !QFile::exists(played));
    const int quiet = pidOf(radio);
    CHECK(quiet && ::kill(quiet, SIGKILL) == 0 && anew(quiet));
    CHECK(wait([&] { const auto s = core->see("web-radio"); return s["available"].toBool() && s["revision"] == 1; }));
    QTest::qWait(1500);
    CHECK(core->says("web-radio", "web-radio.status", "Stopped") && !mpd.playing && core->see("web-radio")["revision"] == 1);
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.status", "Playing"));
    std::puts("PASS NP-05 the radio is killed: what played plays again by itself, and what was stopped stays so");

    const int playing = pidOf(radio);
    core->kill();
    QTest::qWait(1500);
    CHECK(mpd.playing && pidOf(radio) == playing && audio.heard("mpd.service", 1));
    core = std::make_unique<Core>(argv[3], root);
    CHECK(core->ask("show web-radio full") == "ok" && core->ask("show counter full") == "ok");
    CHECK(core->says("web-radio", "web-radio.status", "Playing") && core->says("web-radio", "web-radio.title", "SomaFM Drone Zone"));
    CHECK(core->says("counter", "counter.title", "2"));
    std::puts("PASS NP-06 IVI Core is killed: the radio plays on, and the new Core shows it");

    const auto closed = core->ask("close web-radio");
    if (closed != "gone") qCritical() << closed;
    CHECK(closed == "gone" && mpd.playing && core->press("counter", "counter.play") && core->says("counter", "counter.title", "3"));
    CHECK(core->ask("show web-radio card") == "ok" && core->says("web-radio", "web-radio.status", "Playing"));
    std::puts("PASS NP-07 a view is unloaded and loaded again beside the other; the radio plays on");

    // It hangs: a frozen radio beats no more, and the supervisor sets another in its place.
    CHECK(::kill(pidOf(radio), SIGSTOP) == 0);
    mpd.forget();
    CHECK(core->press("web-radio", "web-radio.next"));
    CHECK(anew(playing) && again());
    std::puts("PASS NP-08 the radio hangs: the supervisor starts it anew, and it plays again");

    CHECK(QFile::exists(played) && supervisor.end() && !QFile::exists(played));
    std::puts("PASS NP-09 an orderly end leaves nothing to play at the next start");
    return 0;
}
