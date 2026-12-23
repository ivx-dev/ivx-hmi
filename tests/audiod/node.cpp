// The audio port for plugins that are Theia nodes: what port.cpp holds for the
// socket, by typed messages and with real processes that are killed and frozen.
//   node_check IVX-AUDIOD-FIXTURE IVX-AUDIOD AUDIO-PLUGIN
// At the product's own addresses, so only in a network namespace of its own.
#include "Fixture.h"
#include "Port.h"
#include <QCoreApplication>
#include <csignal>
#include <cstdio>
#include <linux/tipc.h>

namespace {

// The model's numbers.
enum State { Pending = 1, Delayed, Active, Suspended, Released, Revoked, Denied };
enum Notice { NoNotice, Granted, Restored, Loss, LossTransient, LossCanDuck };
enum Mode { Gain = 1, GainTransient, GainMayDuck };
enum Intent { Playing = 1, Paused, Stopped, SourceChanged };
enum Reason { Ok, UnknownPlugin, UnknownService, UnknownLease, InUse, Invalid, NotCompatible, QueueFull, Expired, Preempted,
              User, GivenBack, Superseded, AudioFailed, NoAnswer, Silence = 99 };

QString Program;

struct Answer {
    int reason = Silence;
    quint64 lease = 0;
    int state = 0;
};

struct Plugin {
    QProcess process;
    QByteArrayList answers, told;
    quint64 revision = 0;
    bool ready = false;

    Plugin(int id, const QString& start, const QStringList& more = {}) {
        QObject::connect(&process, &QProcess::readyReadStandardOutput, &process, [this] {
            while (process.canReadLine()) {
                const auto line = process.readLine().trimmed();
                if (line == "ready") ready = true;
                else (line.startsWith("told") ? told : answers) << line;
            }
        });
        process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        process.start(Program, QStringList{QString::number(id), start} + more);
        if (!QTest::qWaitFor([this] { return ready; }, 5000)) qFatal("no plugin %d %s", id, qPrintable(start));
    }
    ~Plugin() { kill(); }
    void kill() {
        process.kill();
        process.waitForFinished();
    }
    void write(const QString& command) { process.write(command.toUtf8() + "\n"); }
    Answer answer() {
        if (!QTest::qWaitFor([this] { return !answers.isEmpty(); }, 5000)) return {};
        const auto w = answers.takeFirst().split(' ');
        return w.size() == 4 ? Answer{w[1].toInt(), w[2].toULongLong(), w[3].toInt()} : Answer{};
    }
    Answer ask(const QString& command) {
        write(command);
        return answer();
    }
    int reason(const QString& command) { return ask(command).reason; }
    Answer request(const char* service, Mode mode, int ms = 0) {
        return ask(QString("request %1 %2 %3").arg(service).arg(int(mode)).arg(ms));
    }
    // The next decision is this one, and newer than the one before it.
    bool hears(State state, Notice notice, Reason why, bool resume = false) {
        if (!QTest::qWaitFor([this] { return !told.isEmpty(); }, 3000)) {
            qCritical() << "nothing told; expected" << state << notice << why;
            return false;
        }
        const auto line = told.takeFirst();
        const auto w = line.split(' ');
        const bool newer = w.value(1).toULongLong() > std::exchange(revision, w.value(1).toULongLong());
        if (newer && w.value(3).toInt() == state && w.value(4).toInt() == notice && w.value(5).toInt() == why &&
            w.value(6).toInt() == resume) return true;
        qCritical() << "expected" << state << notice << why << resume << "got" << line;
        return false;
    }
    bool granted() { return hears(Pending, NoNotice, Ok) && hears(Active, Granted, Ok); }
    bool quiet(int ms = 200) {
        QTest::qWait(ms);
        return told.isEmpty();
    }
};

// A socket that comes to a plugin's address, on top of whoever has it, and goes.
void visit(uint32_t plugin) {
    sockaddr_tipc at{};
    at.family = AF_TIPC;
    at.addrtype = TIPC_SERVICE_ADDR;
    at.scope = TIPC_NODE_SCOPE;
    at.addr.name.name = {0xd0495301, plugin};
    const int fd = ::socket(AF_TIPC, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (::bind(fd, reinterpret_cast<const sockaddr*>(&at), sizeof at) != 0) qFatal("no address");
    ::close(fd);
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    CHECK(argc == 4);
    Program = argv[3];
    const QString root = qEnvironmentVariable("RUN");
    CHECK(installAudio(root));

    // ---- Who has an id.
    {
        const QByteArray asks = "\ntargets: [ivx]\nneeds: [audio-focus/1]\n"
                                "system: {services: [{name: mpd, provided_by: image, audio: {role: Music}}]}\n";
        CHECK(write(root + "/installed/another/plugin.yaml", "name: another\nid: 1" + asks));
        CHECK(write(root + "/installed/wrong-id/plugin.yaml", "name: wrong-id\nid: 0" + asks));
        const auto installed = ivx::audio::readInstalled({root + "/plugins", root + "/installed"}, root + "/services");
        CHECK(installed.ids == (std::map<uint32_t, QString>{{1, "web-radio"}, {2, "jukebox"}, {3, "talker"}}));
        CHECK(installed.problems.contains("plugin another: id 1 is already web-radio's"));
        CHECK(installed.problems.contains("plugin wrong-id: id must be a whole number, 1 to 65535"));
    }
    std::puts("PASS a plugin's id is its manifest's; one that is taken is not given twice");

    // ---- The product serves it; and only one does.
    {
        Service real(argv[2], root);
        real.launch();
        CHECK(QTest::qWaitFor([&] { return QFile::exists(real.socket); }, 10000));
        Plugin radio(1, "a"), stranger(9, "a");
        CHECK(QTest::qWaitFor([&] { return radio.reason("renew 1") == UnknownLease; }, 3000));
        CHECK(stranger.request("mpd", Gain).reason == UnknownPlugin);
        CHECK(installAudio(root + "/second"));
        Service second(argv[2], root + "/second");
        second.launch();
        CHECK(QTest::qWaitFor([&] { return second.errors.contains("another audio service has the plugins' address"); }, 5000));
        CHECK(QFile::exists(second.socket));  // its socket is there all the same
        for (auto* s : {&second, &real}) {
            s->process->terminate();
            CHECK(s->process->waitForFinished(5000) && s->process->exitCode() == 0);
        }
        CHECK(radio.request("mpd", Gain).reason == Silence);
    }
    std::puts("PASS ivx-audiod serves plugins' nodes, a second one does not; it stops cleanly");

    Service service(argv[1], root, {"--node"});
    CHECK(service.start());
    service.tell("play mpd.service");
    CHECK(service.heard("mpd.service", 0));

    // ---- Request, grant.
    auto radio = std::make_unique<Plugin>(1, "s1");
    CHECK(radio->reason("intent mpd 1") == UnknownService);  // not asked for yet
    CHECK(radio->request("speech", Gain).reason == UnknownService);
    CHECK(radio->request("nothing", Gain).reason == UnknownService);
    auto a = radio->request("mpd", Gain);
    CHECK(a.reason == Ok && a.lease && a.state == Pending && radio->granted() && service.heard("mpd.service", 1));
    auto lease = QString::number(a.lease);
    CHECK(radio->reason("renew " + lease) == Ok && radio->reason("renew 12345") == UnknownLease);
    std::puts("PASS a request, granted by a decision at the plugin's address, renewed; the sound is heard");

    // ---- Ducked, paused, resumed, stopped by the person.
    service.tell("prompt");
    CHECK(radio->hears(Active, LossCanDuck, Ok) && service.heard("mpd.service", 0.25));
    service.tell("end");
    CHECK(radio->hears(Active, Restored, Ok, true) && service.heard("mpd.service", 1));
    service.tell("call");
    CHECK(radio->hears(Suspended, LossTransient, Ok) && service.heard("mpd.service", 0));
    service.tell("end");
    CHECK(radio->hears(Pending, NoNotice, Ok) && radio->hears(Active, Restored, Ok, true));
    service.tell("call");
    CHECK(radio->hears(Suspended, LossTransient, Ok) && radio->reason(QString("intent mpd %1").arg(Paused)) == Ok);
    service.tell("end");
    CHECK(radio->hears(Pending, NoNotice, Ok) && radio->hears(Active, Restored, Ok, false));
    CHECK(radio->reason(QString("intent mpd %1").arg(Stopped)) == Ok);
    CHECK(radio->reason("release " + lease) == Ok && radio->hears(Released, NoNotice, GivenBack));
    CHECK(radio->reason("release " + lease) == Ok && radio->quiet() && service.heard("mpd.service", 0));
    CHECK(radio->reason(QString("intent mpd %1").arg(Playing)) == Ok);
    lease = QString::number(radio->request("mpd", Gain).lease);
    CHECK(radio->granted());
    service.tell("call");
    CHECK(radio->hears(Suspended, LossTransient, Ok) && radio->reason(QString("intent mpd %1").arg(SourceChanged)) == Ok);
    CHECK(radio->hears(Revoked, Loss, User));
    service.tell("end");
    lease = QString::number(radio->request("mpd", Gain).lease);
    CHECK(radio->granted() && radio->reason(QString("intent mpd %1").arg(Playing)) == Ok);
    std::puts("PASS ducked, paused, resumed as the person's intent says, released twice");

    // ---- Two plugins at once; each is killed while it holds something.
    {
        service.tell("play speech.service");
        Plugin talker(3, "t"), jukebox(2, "j");
        CHECK(jukebox.request("mpd", Gain).reason == InUse);
        CHECK(jukebox.reason("release " + lease) == UnknownLease && jukebox.reason("renew " + lease) == UnknownLease);
        CHECK(talker.request("speech", GainMayDuck, 15000).state == Pending && talker.granted());
        CHECK(talker.quiet(0) && radio->hears(Active, LossCanDuck, Ok) && jukebox.quiet());
        CHECK(service.heard("mpd.service", 0.25) && service.heard("speech.service", 1));
        talker.kill();
        CHECK(radio->hears(Active, Restored, Ok, true));
        CHECK(service.heard("mpd.service", 1) && service.heard("speech.service", 0));
        QElapsedTimer since;
        radio->kill();
        since.start();
        CHECK(service.heard("mpd.service", 0));
        std::printf("     a killed holder's sound: off after %lld ms\n", static_cast<long long>(since.elapsed()));
        CHECK(jukebox.request("mpd", Gain).state == Pending && jukebox.granted() && service.heard("mpd.service", 1));
    }
    CHECK(service.heard("mpd.service", 0));
    std::puts("PASS two plugins: neither touches the other's; one that is killed loses its leases and its service");

    // ---- A plugin that starts again.
    {
        // While it lives, another process does not get its address: Theia looks who is there.
        {
            radio = std::make_unique<Plugin>(1, "s2");
            const auto lease = radio->request("mpd", Gain).lease;
            CHECK(lease && radio->granted());
            QProcess second;
            second.start(Program, {"1", "s3"});
            CHECK(second.waitForFinished(5000) && second.exitCode() == 3);
            CHECK(radio->reason(QString("renew %1").arg(lease)) == Ok && service.heard("mpd.service", 1));
            radio->kill();
            CHECK(service.heard("mpd.service", 0));
        }
        // Its next process may ask before the end of this one is known: this one has no address, so that the other
        // can ask at once, and its end is another socket's, which comes to the address and goes.
        {
            Plugin old(1, "old", {"--no-address"});
            const auto lost = old.request("mpd", Gain).lease;
            CHECK(lost);
            radio = std::make_unique<Plugin>(1, "new");
            CHECK(radio->reason(QString("renew %1").arg(lost)) == UnknownLease && service.heard("mpd.service", 0));
            const auto again = radio->request("mpd", Gain).lease;
            CHECK(again && radio->granted() && service.heard("mpd.service", 1));
            visit(1);
            const auto lease = " " + QByteArray::number(again);
            // What it was told may have gone to the other one: so it hears the last word once more.
            CHECK(QTest::qWaitFor([&] { return !radio->told.isEmpty(); }, 3000) && radio->told.takeFirst().contains(lease + " 3 1 0 0"));
            CHECK(radio->reason("renew" + lease) == Ok && service.heard("mpd.service", 1));
            service.tell("call");
            CHECK(radio->hears(Suspended, LossTransient, Ok));
            service.tell("end");
            CHECK(QTest::qWaitFor([&] { return !radio->told.isEmpty() && radio->told.last().contains(lease + " 3 2 0 1"); }, 3000));
            CHECK(service.heard("mpd.service", 1));
            radio->kill();
            CHECK(service.heard("mpd.service", 0));
        }
        // The one after that finds nothing in its way.
        radio = std::make_unique<Plugin>(1, "s4");
        CHECK(radio->request("mpd", Gain).state == Pending && radio->granted() && service.heard("mpd.service", 1));
        service.tell("take");
        CHECK(radio->hears(Revoked, Loss, Preempted) && service.heard("mpd.service", 0));
        CHECK(radio->request("mpd", Gain).state == Pending && radio->granted() && service.heard("mpd.service", 1));
        radio->kill();
        CHECK(service.heard("mpd.service", 0));
        radio = std::make_unique<Plugin>(1, "s5");
        CHECK(radio->request("mpd", Gain).state == Pending && radio->granted() && service.heard("mpd.service", 1));
    }
    std::puts("PASS a restarted plugin takes over, also when its old process is seen to go only later");

    // ---- What a plugin can get wrong.
    {
        Plugin nameless(2, "-"), zero(0, "z");
        CHECK(nameless.request("mpd", Gain).reason == Invalid && zero.request("mpd", Gain).reason == UnknownPlugin);
        for (const char* wrong : {"request mpd 0 0", "request mpd 9 0", "request mpd 2 15001", "request mpd 2 4294967295",
                                  "intent mpd 0", "intent mpd 9"})
            CHECK(radio->reason(wrong) == Invalid);
        CHECK(radio->quiet() && service.heard("mpd.service", 1));
    }
    std::puts("PASS wrong values are answered and change nothing");

    // ---- A plugin that cannot be told gets no turn it would not know of.
    {
        radio->kill();
        Plugin nowhere(2, "n", {"--no-address"});
        CHECK(nowhere.request("mpd", Gain).state == Pending);
        CHECK(QTest::qWaitFor([&] { return service.errors.contains("node.gone jukebox id=2 cannot be told"); }, 4000));
        CHECK(service.heard("mpd.service", 0));

        Plugin frozen(2, "f");
        radio = std::make_unique<Plugin>(3, "g");
        CHECK(frozen.request("mpd", Gain).state == Pending && frozen.granted());
        CHECK(::kill(pid_t(frozen.process.processId()), SIGSTOP) == 0);
        service.errors.clear();
        QElapsedTimer since;
        qint64 worst = 0;
        for (int i = 0; i < 3000 && !service.errors.contains("cannot be told"); ++i) {
            since.start();
            service.tell(i % 2 ? "end" : "prompt");
            worst = std::max(worst, since.elapsed());
        }
        CHECK(service.errors.contains("node.gone jukebox id=2 cannot be told") && worst < 500);
        service.tell("end");
        CHECK(service.heard("mpd.service", 0));
        CHECK(radio->request("speech", GainMayDuck, 5000).state == Pending && radio->granted());
        ::kill(pid_t(frozen.process.processId()), SIGCONT);
        std::printf("     a frozen plugin: the service answered within %lld ms all the time\n", static_cast<long long>(worst));
    }
    std::puts("PASS a plugin without an address, and a frozen one, are let go; the others go on");

    // ---- The service itself: too busy, and restarted.
    {
        radio = std::make_unique<Plugin>(1, "b");
        service.process->write("hold 900\n");
        QTest::qWait(100);
        QElapsedTimer since;
        since.start();
        CHECK(radio->request("mpd", Gain).reason == NoAnswer && since.elapsed() < 700);
        CHECK(QTest::qWaitFor([&] { return service.seen.contains("held"); }, 3000));
        CHECK(radio->quiet(500) && service.heard("mpd.service", 0));  // and it is not granted afterwards
        lease = QString::number(radio->request("mpd", Gain).lease);
        CHECK(radio->granted() && service.heard("mpd.service", 1));

        // Beside the socket: one policy, whichever way a plugin comes.
        Client socket(service.socket, "jukebox");
        CHECK(socket.next()["event"] == "Hello" && socket.reason({{"op", "RegisterStream"}, {"stream", "mpd"}}) == "InUse");
        Client talker(service.socket, "talker");
        CHECK(talker.next()["event"] == "Hello" && talker.reason({{"op", "RegisterStream"}, {"stream", "speech"}}) == "None");
        CHECK(talker.ask({{"op", "RequestFocus"}, {"stream", "speech"}, {"mode", "GAIN_TRANSIENT_MAY_DUCK"},
                          {"durationMs", 5000}})["state"] == "Pending");
        CHECK(radio->hears(Active, LossCanDuck, Ok) && service.heard("mpd.service", 0.25));

        service.kill();
        CHECK(radio->reason("renew " + lease) == Silence);
        CHECK(service.start());
        service.tell("play mpd.service");
        CHECK(radio->reason("renew " + lease) == UnknownLease && service.heard("mpd.service", 0));
        radio->revision = 0;
        radio->told.clear();
        CHECK(radio->request("mpd", Gain).state == Pending && radio->granted() && service.heard("mpd.service", 1));
    }
    std::puts("PASS a busy service does nothing late; one policy for both ports; a new service knows no old lease");
    return 0;
}
