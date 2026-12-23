// Plugins that are nodes, whole: Theia's supervisor with the web radio's process and a
// second plugin's, the audio service, IVI Core with both views, and a stand-in for mpd.
// Every one is a process of its own, and is killed here.
//   check SUPERVISOR AUDIOD-FIXTURE CORE-HOST RADIO RADIO-VIEW RADIO-CONFIG RADIO-YAML COUNTER COUNTER-VIEW COUNTER-YAML
// At the product's addresses, so only in a network namespace of its own.
#include "../audiod/Fixture.h"
#include "FakeMpd.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <csignal>
#include <cstdio>

namespace {

struct Child {
    QProcess process;
    QByteArray seen;
    Child(const QString& program, const QStringList& args, const QStringList& env = {}) {
        QObject::connect(&process, &QProcess::readyReadStandardOutput, &process, [this] { seen += process.readAllStandardOutput(); });
        process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        process.setEnvironment(QProcess::systemEnvironment() + env);
        process.start(program, args);
    }
    ~Child() { kill(); }
    void kill() {
        process.kill();
        process.waitForFinished();
    }
};

struct Core : Child {
    Core(const QString& program, const QString& root) : Child(program, {root + "/plugins", root + "/services"}) {
        if (!QTest::qWaitFor([this] { return seen.contains("listening"); }, 10000)) qFatal("no IVI Core");
    }
    QString ask(const QString& command) {
        const auto from = seen.size();
        process.write(command.toUtf8() + "\n");
        if (!QTest::qWaitFor([&] { return seen.indexOf('\n', from) >= 0; }, 10000)) qFatal("IVI Core: %s", qPrintable(command));
        return QString::fromUtf8(seen.mid(from)).section('\n', 0, 0).mid(2);
    }
    QJsonObject see(const QString& name) { return QJsonDocument::fromJson(ask("see " + name).toUtf8()).object(); }
    bool says(const QString& name, const QString& part, const QString& text, int ms = 5000) {
        QString last;
        if (QTest::qWaitFor([&] { return (last = ask("text " + name + " " + part)) == text; }, ms)) return true;
        qCritical() << part << "says" << last << "not" << text << see(name);
        return false;
    }
    bool press(const QString& name, const QString& part) {
        QString last;
        if (QTest::qWaitFor([&] { return (last = ask("press " + name + " " + part)) == "ok"; }, 5000)) return true;
        qCritical() << part << last << see(name);
        return false;
    }
};

// The process that runs this program; 0: none, or more than one.
int pidOf(const QString& program) {
    int found = 0;
    for (const auto& p : QDir("/proc").entryList({"[0-9]*"}, QDir::Dirs))
        if (QFileInfo("/proc/" + p + "/exe").symLinkTarget() == program) {
            if (found) return 0;
            found = p.toInt();
        }
    return found;
}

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

    FakeMpd mpd((root + "/mpd").toStdString());
    mpd.playing = true;  // from before: nobody is in charge of it
    Service audio(argv[2], root, {"--node"});
    CHECK(audio.start());
    audio.tell("play mpd.service");

    const auto worker = [&](const char* name, const QString& program, const QJsonObject& env) {
        return QJsonObject{{"name", name}, {"type", "worker"}, {"restart", "permanent"}, {"shutdown", 1000},
                           {"start_cmd", QJsonArray{program}}, {"env", env}, {"mem_limit_bytes", 1 << 30}};
    };
    const auto tree = [](const char* name, const QJsonArray& children) {
        return QJsonObject{{"name", name}, {"strategy", "one_for_one"}, {"max_restarts", 9}, {"max_seconds", 5}, {"children", children}};
    };
    auto manifest = tree("root", {tree("plugins", {
        worker("web_radio", radio, {{"THEIA_CONFIG", real(6)}, {"IVX_MPD_SOCKET", root + "/mpd"}}),
        worker("counter", counter, {})})});
    manifest["machine"] = "m";
    CHECK(write(root + "/executor.json", QJsonDocument(manifest).toJson()));
    Child supervisor(argv[1], {}, {"THEIA_SUPERVISOR_MANIFEST=" + root + "/executor.json", "THEIA_INSTALL_DIR=" + root, "THEIA_ROOT_DIR=" + root});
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
    CHECK(old && ::kill(old, SIGKILL) == 0);
    CHECK(core->says("web-radio", "web-radio.status", "Stopped", 10000) && !mpd.playing);
    CHECK(wait([&] { return pidOf(radio) && pidOf(radio) != old; }) && core->see("web-radio")["revision"] == 1);
    CHECK(core->see("counter")["available"].toBool());
    CHECK(core->press("web-radio", "web-radio.play") && core->says("web-radio", "web-radio.status", "Playing") && mpd.playing);
    std::puts("PASS NP-05 the radio is killed while it plays: the sound is off, it comes back stopped and attaches again");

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
    CHECK(core->press("web-radio", "web-radio.next"));
    CHECK(core->says("web-radio", "web-radio.status", "Stopped", 15000) && !mpd.playing);
    std::puts("PASS NP-08 the radio hangs: the supervisor starts it anew");

    supervisor.process.terminate();
    CHECK(supervisor.process.waitForFinished(10000) && supervisor.process.exitCode() == 0);
    return 0;
}
