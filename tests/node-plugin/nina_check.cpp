// The web radio with Nina, all real but the sound's source and her language model:
// scripts/nina-radio builds her and runs this in a network namespace of its own.
//   nina_check SUPERVISOR AUDIOD-FIXTURE CORE-HOST RADIO RADIO-CONFIG RADIO-FOLDER.tar NINA-CORE NINA-TRY HER-RULES
// Her tools are called as her voice calls them; nina-car-try (hers) stands in for the model that asks.
#include "Processes.h"
#include "FakeMpd.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <cstdio>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    CHECK(argc == 10);
    std::setvbuf(stdout, nullptr, _IOLBF, 0);  // in order with what the processes say
    const QString root = qEnvironmentVariable("RUN"), home = root + "/nina", sock = root + "/nina.sock";
    const auto real = [&](int i) { return QFileInfo(argv[i]).canonicalFilePath(); };
    const auto radio = real(4), nina = real(7);
    const auto wait = [](auto condition, int ms = 10000) { return QTest::qWaitFor(condition, ms); };
    const auto run = [](const QString& program, const QStringList& args) {
        Child child(program, args, {"LD_LIBRARY_PATH="});  // the host's programs, not Qt's
        child.process.waitForFinished(40000);
        QCoreApplication::processEvents();
        child.seen += child.process.readAllStandardOutput();
        return child.process.exitStatus() == QProcess::NormalExit ? std::pair(child.process.exitCode(), QString::fromUtf8(child.seen)) : std::pair(-1, QString());
    };
    // Rows of her log of this kind, oldest first.
    const auto log = [&](const QString& kind) {
        return run("/usr/bin/python3", {"-I", "-c", "import sqlite3, sys\nfor r in sqlite3.connect(sys.argv[1]).execute("
                   "'select data from events where kind = ? order by seq', sys.argv[2:]): print(r[0])",
                   home + "/.local/share/nina-car/log.db", kind}).second.split('\n', Qt::SkipEmptyParts);
    };
    const auto attached = [&](int times) { return wait([&] { return log("plugin_attach").size() >= times && log("plugin_loaded").size() >= times; }, 20000); };
    const auto ask = [&](const QString& line, const QString& tool, const QString& args, const QString& want) {
        const auto [code, said] = run(argv[8], {"-home", home, "-sock", sock, "-line", line, "-tool", tool, "-args", args, "-want", want});
        std::printf("--- \"%s\": %s %s\n%s", qPrintable(line), qPrintable(tool), qPrintable(args), qPrintable(said));
        return std::pair(code == 0, said);
    };

    // Installed as the image or the plugin tool does.
    CHECK(QDir().mkpath(root + "/plugins") && run("/bin/tar", {"-C", root + "/plugins", "-xf", argv[6]}).first == 0);
    CHECK(write(root + "/services/mpd.yaml", "name: mpd\nunit: mpd.service\nsocket: unix:///run/mpd/socket\naudio: {role: Music}\n"));
    CHECK(run(argv[8], {"-setup", "-home", home}).first == 0);

    FakeMpd mpd((root + "/mpd").toStdString());
    Service audio(argv[2], root, {"--node"});
    CHECK(audio.start());
    audio.tell("play mpd.service");
    auto manifest = tree("root", {
        worker("web_radio", {radio}, {{"THEIA_CONFIG", real(5)}, {"IVX_MPD_SOCKET", root + "/mpd"}, {"IVX_RADIO_PLAYED", root + "/run/played"}},
               {{"mem_limit_bytes", 1 << 30}, {"nodes", QJsonArray{QJsonObject{{"name", "web_radio_plugin"}, {"reporting", true},
                                                                               {"tipc_type", "0xD0495301"}, {"tipc_instance", "1"}}}}}),
        worker("nina_car_core", {nina, "-home", home, "-grpc", "unix:" + sock, "-rules", argv[9], "-plugins", root + "/plugins",
                                 "-platform", root + "/platform.yaml"},
               {{"LD_LIBRARY_PATH", ""}, {"HOME", home}},
               {{"shutdown", 5000}, {"nodes", QJsonArray{QJsonObject{{"name", "nina_agent"}, {"reporting", true},
                                                                    {"tipc_type", "0xD0495305"}, {"tipc_instance", "0"}}}}})});
    manifest["machine"] = "m";
    CHECK(write(root + "/executor.json", QJsonDocument(manifest).toJson()));
    Supervisor supervisor(argv[1], root);
    Core core(argv[3], root);
    CHECK(core.ask("show web-radio full") == "ok" && core.says("web-radio", "web-radio.status", "Stopped", 10000));
    CHECK(attached(1));
    QFile prompt(root + "/plugins/web-radio/nina/prompt.md"), hers(home + "/.local/state/nina-car/system.md");
    CHECK(prompt.open(QIODevice::ReadOnly) && wait([&] { return hers.exists(); }) && hers.open(QIODevice::ReadOnly));
    CHECK(hers.readAll().contains(prompt.readAll().trimmed()));
    std::printf("her log: %s\n", qPrintable(log("plugin_attach").last()));
    std::puts("PASS NR-01 the radio attaches to IVI Core and to Nina; its part of her prompt is the installed folder's");

    // The first sentence of all is about nothing that plays: its rules say no, and the radio is not asked.
    const QJsonValue revision = core.see("web-radio")["revision"];
    auto [right, said] = ask("stop the radio", "radio_stop", "{}", "refused");
    CHECK(right && log("plugin_call").isEmpty() && core.see("web-radio")["revision"] == revision);
    std::puts("PASS NR-02 stop while quiet: refused by the radio's rules, and no call reaches the radio");

    std::tie(right, said) = ask("play Radio Paradise", "radio_play", R"({"station":"Radio Paradise"})", "confirmed");
    CHECK(right && said.contains(R"("status":"sent")"));
    // By the radio's word that it changed: without it she looks by herself, 12 s later.
    const auto settled = QRegularExpression("(\\d+) ms  package-carry-later").match(said);
    CHECK(settled.hasMatch() && settled.captured(1).toInt() < 6000);
    CHECK(mpd.playing && mpd.heard().find("radioparadise") != std::string::npos && audio.heard("mpd.service", 1));
    CHECK(core.says("web-radio", "web-radio.title", "Radio Paradise") && core.says("web-radio", "web-radio.status", "Playing"));
    // The turn is the radio's own: so the radio is what the car takes the sound from.
    audio.tell("call 60000");
    CHECK(core.says("web-radio", "web-radio.status", "Paused by the car. It goes on by itself.") && !mpd.playing);
    audio.tell("end");
    CHECK(core.says("web-radio", "web-radio.status", "Playing") && mpd.playing);
    std::puts("PASS NR-03 play: Director, rules, call, sent, confirmed by the radio's event; the view has the same station, the radio has the turn");

    // The supervisor is held while she is asked: a radio that is away for good, and not for the 0.2 s it takes.
    const int old = pidOf(radio);
    CHECK(old && ::kill(supervisor.process.processId(), SIGSTOP) == 0 && ::kill(old, SIGKILL) == 0);
    CHECK(wait([&] { return !log("plugin_unloaded").isEmpty(); }));
    const auto calls = log("plugin_call").size();
    std::tie(right, said) = ask("put Groove Salad on", "radio_play", R"({"station":"SomaFM Groove Salad"})", "refused");
    CHECK(said.contains("is not running at the moment") && log("plugin_call").size() == calls);
    mpd.forget();
    CHECK(::kill(supervisor.process.processId(), SIGCONT) == 0);
    CHECK(wait([&] { return pidOf(radio) && pidOf(radio) != old; }) && attached(2));
    CHECK(wait([&] { return mpd.heard().find("radioparadise") != std::string::npos; }) && core.says("web-radio", "web-radio.status", "Playing") && mpd.playing);
    std::tie(right, said) = ask("what plays now", "radio_now", "{}", "ok");
    CHECK(right && said.contains("RADIO_PLAYING") && said.contains("Radio Paradise"));
    std::tie(right, said) = ask("now Groove Salad please", "radio_play", R"({"station":"SomaFM Groove Salad"})", "confirmed");
    CHECK(right && core.says("web-radio", "web-radio.title", "SomaFM Groove Salad") && core.says("web-radio", "web-radio.status", "Playing"));
    std::puts("PASS NR-04 the radio is killed while it plays: she says it is not running; it comes back, attaches to both, plays again by itself, and she uses it");

    const int playing = pidOf(radio), herself = pidOf(nina);
    const auto before = core.see("web-radio");
    mpd.forget();
    CHECK(herself && ::kill(herself, SIGKILL) == 0);
    CHECK(wait([&] { return pidOf(nina) && pidOf(nina) != herself; }, 20000) && attached(3));
    CHECK(mpd.playing && pidOf(radio) == playing && core.see("web-radio") == before && mpd.heard().find("stop") == std::string::npos);
    std::tie(right, said) = ask("what is on", "radio_now", "{}", "ok");
    CHECK(right && said.contains("RADIO_PLAYING") && said.contains("SomaFM Groove Salad"));
    std::puts("PASS NR-05 Nina is killed while it plays: the sound goes on, she attaches again and knows what plays");

    CHECK(supervisor.end());
    return 0;
}
