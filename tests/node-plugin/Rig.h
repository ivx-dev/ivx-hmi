#pragma once

// Plugins that are nodes, whole, at the product's addresses: Theia's supervisor with their
// processes, the audio service, IVI Core with their views and, if she is given, the real Nina.
//   PROGRAM SUPERVISOR AUDIOD-FIXTURE CORE-HOST (FOLDER.tar [PROCESS CONFIG.json])... [VEHICLE-STANDIN] [VEHICLE-SIMULATOR DATABROKER KEY] [NINA-CORE NINA-TRY HER-RULES]
// Only in a network namespace of its own. A plugin gets what its plugin.yaml asks for and
// nothing else: its system parts are in the platform's table, its folders are made.
#include "Processes.h"
#include "Plugin.h"
#include <functional>
#include <QCoreApplication>
#include <QThread>
#include <cstdio>
#include <sys/stat.h>

struct Plugin {
    QString name, package, program, config;
    ivx::PluginManifest manifest;
    QJsonObject env;  // for its process, beside what every one gets
};

struct Rig {
    static void need(bool good, const char* what = "the test cannot be set up: see Rig.h") {
        if (!good) qFatal("%s", what);
    }
    const QString root = qEnvironmentVariable("RUN"), home = root + "/nina", sock = root + "/nina.sock";
    // Every plugin's process gets a system bus of the test's own, with nothing on it: no plugin under test reaches the
    // machine's own bus (BlueZ, NetworkManager, logind), whatever it asks for there. A plugin's own test may give it another.
    const QString systemBus = "unix:path=" + root + "/system_bus";
    std::vector<Plugin> plugins;
    std::unique_ptr<Service> audio;
    std::unique_ptr<Supervisor> supervisor;
    std::unique_ptr<Core> core;

    Rig(int argc, char** argv) {
        std::setvbuf(stdout, nullptr, _IOLBF, 0);  // in order with what the processes say
        need(argc > 6, "arguments: see Rig.h");
        for (int i = 1; i < argc; ++i) args_ << argv[i];
        need(QDir().mkpath(root + "/plugins") && QDir().mkpath(root + "/run") && QDir().mkpath(root + "/state"));
        qsizetype i = 3;
        for (; i < args_.size() && args_[i].endsWith(".tar"); i += 3) {
            need(run("/bin/tar", {"-C", root + "/plugins", "-xf", args_[i]}).first == 0);
            if (i + 2 >= args_.size() || !args_[i + 2].endsWith(".json")) {  // `served_by: ivi-core`: a folder and no process
                i -= 2;
                continue;
            }
            Plugin p;
            p.program = QFileInfo(args_[i + 1]).canonicalFilePath();
            p.config = QFileInfo(args_[i + 2]).canonicalFilePath();
            p.name = QFileInfo(args_[i]).completeBaseName();
            p.package = QString(p.name).replace('-', '_');
            const auto read = ivx::readPlugin(root + "/plugins/" + p.name);
            if (read.outcome != ivx::PluginRead::Loaded) qFatal("%s: %s", qPrintable(p.name), qPrintable(read.reason));
            p.manifest = read.manifest;
            for (const auto& folder : p.manifest.folders) need(QDir().mkpath(root + "/" + folder + "/" + p.name));
            for (const auto& [service, roles] : p.manifest.services)
                need(write(root + "/services/" + service + ".yaml", ("name: " + service + "\nunit: " + service + ".service\nsocket: unix:///run/" +
                      service + "/socket\n" + (roles.isEmpty() ? QString() : roles.size() == 1 ? "audio: {role: " + roles[0] + "}\n"
                                                                                                : "audio: {roles: [" + roles.join(", ") + "]}\n")).toUtf8()));
            plugins.push_back(p);
        }
        for (const char* closed : {"/run", "/state"}) need(::chmod(qPrintable(root + closed), 0555) == 0);
        if (i < args_.size() && args_[i].endsWith("/vehicle-standin")) vehicle_ = QFileInfo(args_[i++]).canonicalFilePath();
        if (i < args_.size() && args_[i].endsWith("/intents-standin")) intents_ = QFileInfo(args_[i++]).canonicalFilePath();
        if (i + 2 < args_.size() && args_[i].endsWith("/vehicle-simulator")) {
            // Its socket's name has to be short, and the folder of a test may not be.
            char name[] = "/tmp/ivx-car-XXXXXX";
            need(::mkdtemp(name) != nullptr);
            car_ = name;
            simulator_ = {QFileInfo(args_[i]).canonicalFilePath(), QFileInfo(args_[i + 1]).canonicalFilePath(), QFileInfo(args_[i + 2]).absoluteFilePath()};
            for (auto& p : plugins)
                for (const auto& [key, value] : {std::pair{"", "unix:" + car_ + "/s"}, {"_TOKEN", QFileInfo(simulator_[2]).path() + "/reader.token"}, {"_ACTUATE", car_ + "/actuate"}})
                    p.env[QString("IVX_VEHICLE_BROKER") + key] = value;
            i += 3;
        }
        her_ = args_.mid(i);
        if (const auto judge = qEnvironmentVariable("JUDGE"); !judge.isEmpty()) judge_ = {"-judge", judge};  // only a bench build of her core has it
        need(!plugins.empty() && (her_.isEmpty() || her_.size() == 3));
    }

    ~Rig() {
        if (bus_.state() != QProcess::NotRunning) {
            bus_.kill();
            bus_.waitForFinished();
        }
        simulated_.reset();
        if (!car_.isEmpty()) QDir(car_).removeRecursively();
    }
    bool withNina() const { return !her_.isEmpty(); }
    Plugin& plugin(const QString& name) {
        for (auto& p : plugins)
            if (p.name == name) return p;
        qFatal("no plugin %s", qPrintable(name));
    }
    static bool wait(auto condition, int ms = 10000) { return QTest::qWaitFor(condition, ms); }

    bool startAudio() {
        audio = std::make_unique<Service>(args_[1], root, QStringList{"--node"});
        return audio->start();
    }
    bool startSystemBus() {
        if (bus_.state() != QProcess::NotRunning) return true;
        const QString conf = root + "/system_bus.conf";
        if (!write(conf, ("<!DOCTYPE busconfig PUBLIC \"-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN\" "
                          "\"http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd\">\n<busconfig><type>system</type><listen>" + systemBus +
                          "</listen><auth>EXTERNAL</auth><policy context=\"default\"><allow send_destination=\"*\"/><allow receive_sender=\"*\"/><allow own=\"*\"/>"
                          "</policy></busconfig>\n").toUtf8()))
            return false;
        QProcessEnvironment plain;  // the machine's program, without the test's libraries
        plain.insert("PATH", "/usr/bin:/bin");
        bus_.setProcessEnvironment(plain);
        bus_.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        bus_.start("/usr/bin/dbus-daemon", {"--nofork", "--nopidfile", "--config-file=" + conf});
        return comesUp(bus_, "system bus", [&] { return QFileInfo::exists(root + "/system_bus"); }, [] { return QByteArray(); });  // its errors are in the test's log
    }
    // The supervisor with every process, as the image's manifest has them; then IVI Core.
    bool start() {
        if (!audio && !startAudio()) return false;
        if (!startSystemBus()) return false;
        if (!simulator_.isEmpty() && !simulated_) {
            simulated_ = std::make_unique<Child>(simulator_[0], QStringList{simulator_[1], simulator_[2], car_ + "/s", root + "/vehicle", car_ + "/actuate"});
            if (!comesUp(simulated_->process, "simulated vehicle", [&] { return QFileInfo::exists(car_ + "/s"); }, [&] { return simulated_->seen; })) return false;
        }
        QJsonArray children;
        const auto node = [](const QString& name, const char* type, uint32_t instance) {
            return QJsonArray{QJsonObject{{"name", name}, {"reporting", true}, {"tipc_type", type}, {"tipc_instance", QString::number(instance)}}};
        };
        for (const auto& p : plugins) {
            if (hers(p)) continue;
            QJsonObject env{{"THEIA_CONFIG", p.config}, {"IVX_PLUGIN_RUN", root + "/run"}, {"IVX_PLUGIN_STATE", root + "/state"},
                            {"DBUS_SYSTEM_BUS_ADDRESS", systemBus}};
            for (const auto& key : p.env.keys()) env[key] = p.env[key];
            // As in the image: a group of its own, which gives up alone.
            auto group = tree((p.package + "_group").toUtf8().constData(),
                              {worker(p.package.toUtf8().constData(), {p.program}, env,
                                      {{"mem_limit_bytes", MemoryLimit}, {"nodes", node(p.package + "_plugin", "0xD0495301", p.manifest.id)}})});
            group["on_limit"] = "stop_group";
            children << group;
        }
        if (!vehicle_.isEmpty())
            children << worker("vehicle_observer", {vehicle_}, {{"IVX_VEHICLE_STANDIN", root + "/vehicle"}}, {{"nodes", node("vehicle_observer", "0xD0495201", 0)}});
        if (!intents_.isEmpty())
            children << worker("nina_intents", {intents_}, {{"NINA_INTENTS_STANDIN", root + "/intents"}}, {{"nodes", node("intents", "0xD049530B", 0)}});
        if (withNina()) {
            if (!setUp_ && run(her_[1], {"-setup", "-home", home}).first != 0) return false;
            setUp_ = true;
            nina_ = QFileInfo(her_[0]).canonicalFilePath();
            children << worker("nina_car_core", QStringList{nina_, "-home", home, "-grpc", "unix:" + sock, "-rules", her_[2], "-plugins", root + "/plugins",
                                                 "-platform", root + "/platform.yaml"} + judge_,
                               {{"LD_LIBRARY_PATH", ""}, {"HOME", home}}, {{"shutdown", 5000}, {"nodes", node("nina_agent", "0xD0495305", 0)}});
        }
        auto manifest = tree("root", children);
        manifest["machine"] = "m";
        if (!write(root + "/executor.json", QJsonDocument(manifest).toJson())) return false;
        return startSupervisor() && startCore();
    }
    // With every plugin's process.
    bool startSupervisor() {
        supervisor = std::make_unique<Supervisor>(args_[0], root);
        return comesUp(supervisor->process, "plugins' processes from the supervisor", [&] {
            return std::all_of(plugins.begin(), plugins.end(), [&](const auto& p) { return hers(p) || pid(p); });
        }, [&] { return supervisor->logged + supervisor->seen; });
    }
    bool startCore() {
        core.reset();
        core = std::make_unique<Core>(args_[2], root);
        return true;
    }

    // What Nina's stand-in for the intents says from now on, and what she was asked since the test began: nina/standin.cc.
    bool nina(const QByteArray& lines) const { return write(root + "/intents", lines); }
    QStringList asked() const {
        QFile f(root + "/intents.asked");
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts) : QStringList();
    }

    // What the vehicle's stand-in and the simulated one say from now on: vehicle/README.md.
    bool vehicle(const QByteArray& lines) const {
        const bool good = write(root + "/vehicle", lines);
        if (!good || !simulated_) return good;
        QTest::qWait(400);  // it reads them ten times a second, and the Databroker tells who listens
        const auto so = [&] {
            QFile file(root + "/vehicle.so");
            return file.open(QIODevice::ReadOnly) && file.readAll() == lines;
        };
        return wait(so, 15000);
    }
    bool area(const char* words) const { return vehicle(QByteArray("area ") + words + "\n"); }
    int vehiclePid() const { return pidOf(vehicle_); }
    int databrokerPid() const { return pidOf(simulator_.value(1)); }
    qsizetype carried() const {  // the requests that have reached the simulated vehicle
        QFile file(root + "/vehicle.carried");
        return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
    }

    // The processes that have the plugins' pages: the engine's own start them, so those with one of them as the parent.
    static QStringList renderers() {
        const auto all = run("/usr/bin/pgrep", {"-f", "QtWebEngineProcess --type="}).second.split('\n', Qt::SkipEmptyParts);
        return all.isEmpty() ? all : run("/usr/bin/pgrep", {"-P", all.join(',')}).second.split('\n', Qt::SkipEmptyParts);
    }

    // ---- One plugin.
    static int pid(const Plugin& p) { return pidOf(p.program); }
    bool hers(const Plugin& p) const { return p.manifest.served && withNina(); }  // she has its node; else its stand-in
    static QStringList kinds(const Plugin& p) {
        QStringList out;
        for (const auto& one : p.manifest.ui["presentations"].toArray()) out << one.toObject()["kind"].toString();
        if (!p.manifest.settings.isEmpty()) out << "settings";  // IVI Core makes that panel
        return out;
    }
    // Shown so, and the plugin's own state is there.
    bool show(const Plugin& p, const QString& kind) {
        const auto said = core->ask("show " + p.name + " " + kind);
        if (said != "ok") qCritical() << p.name << kind << said;
        return said == "ok" && available(p);
    }
    bool available(const Plugin& p) {
        return wait([&] { const auto s = core->see(p.name); return s["available"].toBool() && s["revision"].toInteger() > 0; });
    }
    // Another process than this one is there, and its view shows its state.
    struct Life { int pid; QString start; };
    Life life(const Plugin& p) { return {pid(p), core->see(p.name)["start"].toString()}; }
    bool anew(const Plugin& p, const Life& old) {
        return wait([&] { return pid(p) && pid(p) != old.pid; }, 15000) &&
               wait([&] { const auto s = core->see(p.name); return s["available"].toBool() && s["start"].toString() != old.start; });
    }
    bool kill(const Plugin& p, int signal = SIGKILL) {  // SIGSTOP: it hangs, and the supervisor has to see that
        const auto old = life(p);
        return old.pid && !old.start.isEmpty() && ::kill(old.pid, signal) == 0 && anew(p, old);
    }

    // ---- Nina. Her tools are called as her voice calls them; nina-car-try stands in for the model that asks.
    int herPid() const { return pidOf(nina_); }
    QStringList log(const QString& kind) const {  // rows of her log of this kind, oldest first
        return run("/usr/bin/python3", {"-I", "-c", "import sqlite3, sys\nfor r in sqlite3.connect(sys.argv[1]).execute("
                   "'select data from events where kind = ? order by seq', sys.argv[2:]): print(r[0])",
                   home + "/.local/share/nina-car/log.db", kind}).second.split('\n', Qt::SkipEmptyParts);
    }
    bool attached(qsizetype times) const {  // so often since the test began
        if (wait([&] { return log("plugin_attach").size() >= times && log("plugin_loaded").size() >= times; }, 20000)) return true;
        for (const auto& why : log("plugin_refused")) qCritical() << "Nina did not take it:" << qPrintable(why);
        return false;
    }
    bool prompted(const Plugin& p) const {  // the installed prompt.md is part of hers
        QFile prompt(root + "/plugins/" + p.name + "/nina/prompt.md"), hers(home + "/.local/state/nina-car/system.md");
        return prompt.open(QIODevice::ReadOnly) && wait([&] { return hers.exists(); }) && hers.open(QIODevice::ReadOnly) &&
               hers.readAll().contains(prompt.readAll().trimmed());
    }
    std::pair<int, QString> asked(const QString& line, const QString& tool, const QString& args, const QString& want, const QString& act,
                                  const std::function<void()>& meanwhile) const {
        return run(her_[1], {"-home", home, "-sock", sock, "-line", line, "-tool", tool, "-args", args, "-want", want, "-act", act}, meanwhile);
    }
    std::pair<bool, QString> ask(const QString& line, const QString& tool, const QString& args, const QString& want, const QString& act = "request",
                                const std::function<void()>& meanwhile = {}) const {  // meanwhile: while she is at it
        const auto [code, said] = asked(line, tool, args, want, act, meanwhile);
        std::printf("--- \"%s\": %s %s\n%s", qPrintable(line), qPrintable(tool), qPrintable(args), qPrintable(said));
        return {code == 0, said};
    }
    // What a tool that only reads told her. It ends the test if the question did not end well: nothing said is no answer.
    QString read(const QString& line, const QString& tool) const {
        auto [right, said] = ask(line, tool, "{}", "ok");
        if (!right) qFatal("%s: %s", qPrintable(tool), qPrintable(said));
        return said.remove('\\');
    }
    // It has to end as `want` says without a deed: what she was told; empty: it ended otherwise. nina-car-try fails such an
    // end of anything but a refusal, by these words; a test that passes prints no FAIL, so they are printed as expected.
    QString without(const QString& line, const QString& tool, const QString& args, const QString& want) const {
        auto [code, said] = asked(line, tool, args, want, "request", {});
        const bool right = code == 1 && said.contains("FAIL judged \"\", called \"\"");
        if (right) said.replace("FAIL judged", "EXPECTED: " + want + ", judged");
        std::printf("--- \"%s\": %s %s\n%s", qPrintable(line), qPrintable(tool), qPrintable(args), qPrintable(said));
        return right ? said : QString();
    }
    // Her model calls a tool that she does not have.
    bool noTool(const QString& line, const QString& tool, const QString& args) const {
        const auto said = without(line, tool, args, "error");
        return said.contains("the tool declared to her: false") && said.contains("no such tool here: " + tool + ": nothing was done");
    }

    // DRIVE: a command of whoever runs this by hand, for as long as it likes, against all that stands here (README.md).
    // True: it ran, and there is nothing else to test.
    bool driven() const {
        const auto command = qEnvironmentVariable("DRIVE");
        if (command.isEmpty()) return false;
        QProcess drive;
        auto env = QProcessEnvironment::systemEnvironment();
        env.remove("LD_LIBRARY_PATH");  // Qt's, not the host's programs'
        env.insert("NINA_HOME", home);
        env.insert("NINA_SOCK", sock);
        env.insert("NINA_TRY", her_.value(1));
        drive.setProcessEnvironment(env);
        drive.setProcessChannelMode(QProcess::ForwardedChannels);
        QEventLoop until;
        QObject::connect(&drive, &QProcess::finished, &until, &QEventLoop::quit);
        drive.start("/bin/sh", {"-c", command});
        need(drive.waitForStarted());
        until.exec();
        std::printf("DRIVE ended with %d\n", drive.exitStatus() == QProcess::NormalExit ? drive.exitCode() : -1);
        return true;
    }

    static std::pair<int, QString> run(const QString& program, const QStringList& args, const std::function<void()>& meanwhile = {}) {
        Child child(program, args, {"LD_LIBRARY_PATH="});  // the host's programs, not Qt's
        if (meanwhile) meanwhile();
        child.process.waitForFinished(40000);
        QCoreApplication::processEvents();
        child.seen += child.process.readAllStandardOutput();
        return child.process.exitStatus() == QProcess::NormalExit ? std::pair(child.process.exitCode(), QString::fromUtf8(child.seen)) : std::pair(-1, QString());
    }

    static constexpr int MemoryLimit = 1 << 30;

private:
    QStringList args_, her_, judge_, simulator_;
    QString car_;  // the simulated vehicle's folder
    std::unique_ptr<Child> simulated_;
    QProcess bus_;  // the system bus of the test's own
    QString nina_, vehicle_, intents_;
    bool setUp_ = false;  // her home, once
};
