// The audio port for plugins that are Theia nodes: what port.cpp holds for the
// socket, by typed messages and with real processes that are killed and frozen.
//   node_check IVX-AUDIOD-FIXTURE IVX-AUDIOD AUDIO-PLUGIN PAGE-PLUGIN
// At the product's own addresses, so only in a network namespace of its own.
#include "Fixture.h"
#include "Port.h"
#include <QCoreApplication>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <linux/tipc.h>
#include <thread>

namespace {

// The model's numbers.
enum State { Pending = 1, Delayed, Active, Suspended, Released, Revoked, Denied };
enum Notice { NoNotice, Granted, Restored, Loss, LossTransient, LossCanDuck };
enum Mode { Gain = 1, GainTransient, GainMayDuck };
enum Intent { Playing = 1, Paused, Stopped, SourceChanged };
enum Reason { Ok, UnknownPlugin, UnknownService, UnknownLease, InUse, Invalid, NotCompatible, QueueFull, Expired, Preempted,
              User, GivenBack, Superseded, AudioFailed, NoAnswer, NoCard, Silence = 99 };

// Which seat a turn was heard from.
enum Seat { NotDetermined, Driver, FrontPassenger, Rear };

QString Program;

struct Answer {
    int reason = Silence;
    quint64 lease = 0;
    int state = 0;
    bool muted = false;  // a focus answer's: this plugin's call is muted by the service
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
        if (w.size() != 4 && w.size() != 5) return {};  // the seat's answer has three numbers, a focus answer four
        return Answer{w[1].toInt(), w[2].toULongLong(), w[3].toInt(), w.size() == 5 && w[4] == "1"};
    }
    Answer ask(const QString& command) {
        write(command);
        return answer();
    }
    int reason(const QString& command) { return ask(command).reason; }
    Answer request(const char* service, Mode mode, int ms = 0, const char* role = "") {
        return ask(QString("request %1 %2 %3 %4").arg(service).arg(int(mode)).arg(ms).arg(role).trimmed());
    }
    // Nina's question; -1: no answer in her 100 ms. `ms`: how long it took, connecting included.
    int seat(const QString& turn = "3000 500", bool standIn = true, int* ms = nullptr) {
        const auto a = ask("heard " + turn);
        if (a.reason == Silence) return -1;
        if (ms) *ms = a.state;
        return bool(a.lease) == standIn ? a.reason : -2;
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

// The process of a plugin whose page plays (page.cc).
struct PagePlugin {
    QProcess process;
    QByteArrayList lines;
    explicit PagePlugin(const char* program) {
        QObject::connect(&process, &QProcess::readyReadStandardOutput, &process, [this] {
            while (process.canReadLine()) lines << process.readLine().trimmed();
        });
        process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        process.start(program, {"4"});
        if (!next("ready")) qFatal("no page plugin");
    }
    ~PagePlugin() {
        process.kill();
        process.waitForFinished();
    }
    bool next(const QByteArray& line, int ms = 3000) {
        if (QTest::qWaitFor([this] { return !lines.isEmpty(); }, ms) && lines.first() == line) return lines.removeFirst(), true;
        qCritical() << "expected" << line << "got" << lines;
        return false;
    }
    bool page(const QByteArray& word, int turn) {  // enum Turn { None, Asked, Mine, Held }
        process.write(word + "\n");
        return next("turn " + QByteArray::number(turn));
    }
    bool quiet() { QTest::qWait(300); return lines.isEmpty(); }
};

// Another holder of a plugin's address, on top of whoever has it: it takes every
// connection that TIPC gives it, and says nothing.
class Guest {
public:
    explicit Guest(uint32_t plugin) : fd_(::socket(AF_TIPC, SOCK_SEQPACKET | SOCK_CLOEXEC, 0)) {
        const auto at = address(plugin);
        if (::bind(fd_, reinterpret_cast<const sockaddr*>(&at), sizeof at) != 0 || ::listen(fd_, 4) != 0) qFatal("no address");
        thread_ = std::thread([this] {
            std::vector<int> taken;
            while (!leaving_) {
                pollfd p{fd_, POLLIN, 0};
                if (::poll(&p, 1, 10) == 1) taken.push_back(::accept4(fd_, nullptr, nullptr, SOCK_CLOEXEC));
            }
            for (const int fd : taken) ::close(fd);
        });
    }
    ~Guest() {
        leaving_ = true;
        thread_.join();
        ::close(fd_);
    }
    static sockaddr_tipc address(uint32_t plugin) {
        sockaddr_tipc at{};
        at.family = AF_TIPC;
        at.addrtype = TIPC_SERVICE_ADDR;
        at.scope = TIPC_NODE_SCOPE;
        at.addr.name.name = {0xd0495301, plugin};
        return at;
    }

private:
    const int fd_;
    std::atomic<bool> leaving_ = false;
    std::thread thread_;
};

// One connection to a plugin's address, and away again.
void knock(uint32_t plugin) {
    auto to = Guest::address(plugin);
    to.scope = 0;
    const int fd = ::socket(AF_TIPC, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (::connect(fd, reinterpret_cast<const sockaddr*>(&to), sizeof to) != 0) qFatal("nobody there");
    ::close(fd);
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    CHECK(argc == 5);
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
        CHECK(installed.ids == (std::map<uint32_t, QString>{{1, "web-radio"}, {2, "jukebox"}, {3, "talker"}, {4, "films"}, {5, "projector"}, {6, "dialer"}}));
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
        CHECK(radio.seat("3000 500", false) == NotDetermined);  // no microphone here knows, and no stand-in was asked for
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

    const QString said = root + "/heard-from";
    Service service(argv[1], root, {"--node", "--heard-from-standin", said, "--call-state", root});
    const QString marker = root + "/call-muted";  // a call's mute over the service's restart
    CHECK(service.start());
    CHECK(service.seen.contains("callmute off\n"));  // a call's mute: off from the start, so no call begins muted

    // ---- Which seat a turn was heard from, as the emulator's stand-in has it.
    {
        Plugin nina(9, "n");
        CHECK(nina.seat() == Driver);  // nothing is said: whoever sits at the desk
        for (const auto& [word, seat] : {std::pair{"passenger\n", FrontPassenger}, {"rear", Rear}, {"unknown\n", NotDetermined},
                                         {"driver\n", Driver}, {"boot\n", NotDetermined}, {"", NotDetermined}, {"rear\n", Rear}})
            CHECK(write(said, word) && nina.seat() == seat);
        // It ends before it begins; it has not ended yet; it has no times.
        CHECK(nina.seat("500 3000") == NotDetermined && nina.seat("500 -60000") == NotDetermined && nina.seat("0 0") == NotDetermined);
        // The service is busy, and a plugin's question waits for it: hers does not.
        Plugin radio(1, "q");
        service.process->write("hold 600\n");
        QTest::qWait(50);
        radio.write("request mpd 1 0");
        QTest::qWait(50);
        int worst = 0;
        for (int i = 0; i < 20; ++i) {
            int ms = 0;
            CHECK(nina.seat("3000 500", true, &ms) == Rear);
            worst = std::max(worst, ms);
        }
        CHECK(radio.answers.isEmpty());  // it did wait all the while
        std::printf("     asked 20 times while the service was busy: at most %d ms\n", worst);
        CHECK(radio.answer().reason == NoAnswer && QTest::qWaitFor([&] { return service.seen.contains("held"); }, 3000));
        CHECK(!service.errors.contains("rear") && !service.errors.contains("heard"));
        CHECK(QFile::remove(said));
    }
    std::puts("PASS the seat a turn was heard from: the stand-in's word at each question, at once also when the service is busy, never in its log");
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

    // ---- A plugin whose sound is made by its page, in the System UI's own processes.
    {
        radio = std::make_unique<Plugin>(1, "p");
        CHECK(radio->request("mpd", Gain).state == Pending && radio->granted() && service.heard("mpd.service", 1));
        service.tell("play ivx-system-ui.service");
        Plugin films(4, "f"), jukebox(2, "j");
        CHECK(service.heard("ivx-system-ui.service", 0) && service.heard("mpd.service", 1));  // not before it is asked for
        CHECK(jukebox.request("page", Gain).reason == UnknownService);                         // its manifest does not name it
        CHECK(films.request("page", Gain).state == Pending && films.granted());
        CHECK(radio->hears(Revoked, Loss, Preempted) && service.heard("mpd.service", 0) && service.heard("ivx-system-ui.service", 1));
        service.tell("prompt");
        CHECK(films.hears(Active, LossCanDuck, Ok) && service.heard("ivx-system-ui.service", 0.25));
        service.tell("end");
        CHECK(films.hears(Active, Restored, Ok, true) && service.heard("ivx-system-ui.service", 1));
        // The player closes its sound while it is paused, and opens another.
        service.tell("stop ivx-system-ui.service");
        service.tell("play ivx-system-ui.service");
        CHECK(service.heard("ivx-system-ui.service", 1));
        CHECK(radio->request("mpd", Gain).state == Pending && radio->granted() && films.hears(Revoked, Loss, Preempted));
        CHECK(service.heard("ivx-system-ui.service", 0) && service.heard("mpd.service", 1));
        // As plugins/common/PageSound.h does it for a plugin.
        films.kill();
        PagePlugin film(argv[4]);
        const char* const it = "ivx-system-ui.service";
        CHECK(film.page("playing", 1) && radio->hears(Revoked, Loss, Preempted) && service.heard(it, 1) && service.heard("mpd.service", 0));
        CHECK(film.page("playing", 2) && film.quiet());  // it says so again and again: one turn
        service.tell("call");
        CHECK(film.next("say pause") && film.page("paused", 3));
        film.process.write("playing\n");  // pressed during the call: not now
        CHECK(film.next("say pause") && film.next("turn 3"));
        service.tell("end");
        CHECK(film.next("say play") && film.page("playing", 2) && service.heard(it, 1));
        CHECK(film.page("paused", 0) && film.quiet() && service.heard(it, 0));       // the person: the turn is given back
        CHECK(film.page("playing", 1) && service.heard(it, 1));
        CHECK(radio->request("mpd", Gain).state == Pending && radio->granted() && film.next("say stop") && service.heard(it, 0));
        CHECK(film.page("playing", 1) && radio->hears(Revoked, Loss, Preempted) && service.heard(it, 1));
        CHECK(QTest::qWaitFor([&] { return service.heard(it, 0); }, 6000) && film.quiet());  // the page has said nothing for so long
        CHECK(film.page("playing", 1) && service.heard(it, 1) && film.page("stopped", 0) && service.heard(it, 0));
        service.tell("stop ivx-system-ui.service");
        radio->kill();
        CHECK(service.heard("mpd.service", 0));
    }
    std::puts("PASS what a page plays is its plugin's: silent until it asks, lowered and ended like the radio, the radio ends for it");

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
        // Its next process may ask before the end of this one is known. Theia lets no two have the address, so the old
        // one has none here, and a guest is there in its place. TIPC gives connections to the two in turn: with one
        // more or less, the service meets the guest once, and what it tells is lost.
        int lost = 0;
        for (const bool more : {false, true}) {
            Plugin old(1, "old", {"--no-address"});
            const auto before = old.request("mpd", Gain).lease;
            CHECK(before);
            radio = std::make_unique<Plugin>(1, "new");
            CHECK(radio->reason(QString("renew %1").arg(before)) == UnknownLease && service.heard("mpd.service", 0));
            uint64_t again = 0;
            {
                Guest guest(1);
                if (more) knock(1);
                again = radio->request("mpd", Gain).lease;
                CHECK(again && service.heard("mpd.service", 1));
                QTest::qWait(300);
                lost += radio->told.isEmpty();
                radio->told.clear();
            }
            const auto lease = " " + QByteArray::number(again);
            // The guest has gone: a new connection, and the last word once more.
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
        CHECK(lost == 1);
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

    // ---- A part with several roles: the ask names the role; each binds the stream whose media.role names it.
    {
        Plugin projector(5, "p");
        CHECK(projector.request("projection", Gain).reason == UnknownService);  // which of its roles: an old ask cannot say
        CHECK(projector.request("projection", Gain, 0, "Alarm").reason == UnknownService);
        service.errors.clear();
        service.tell("play projection.service Call");
        service.tell("play projection.service Music");
        service.tell("play projection.service Alarm");
        CHECK(QTest::qWaitFor([&] { return service.errors.contains("aud.undeclared unit=projection.service role=Alarm"); }, 3000));
        CHECK(!service.errors.contains("role=Call") && !service.errors.contains("role=Music"));
        CHECK(service.heard("projection.service/Call", 0) && service.heard("projection.service/Music", 0));
        const auto call = projector.request("projection", Gain, 0, "Call");
        CHECK(call.reason == Ok && call.state == Pending && projector.granted() && service.heard("projection.service/Call", 1));
        CHECK(service.heard("projection.service/Music", 0) && service.heard("projection.service/Alarm", 0));  // asked by nobody; declared by none
        const auto music = projector.request("projection", Gain, 0, "Music");
        CHECK(music.reason == Ok && projector.granted() && service.heard("projection.service/Music", 0.15));  // under the call
        CHECK(service.heard("projection.service/Call", 1));  // nothing ducks a call
        // Its duck goes with it (a prompt of the case before may still duck music by its own).
        CHECK(projector.reason("release " + QString::number(call.lease)) == Ok &&
              (service.heard("projection.service/Music", 1) || service.heard("projection.service/Music", 0.25)));
        for (const char* role : {"Call", "Music", "Alarm"}) service.tell(QByteArray("stop projection.service ") + role);
    }
    std::puts("PASS a part's several roles over the node port: the ask names one; a stream of an undeclared role stays muted and is said");

    // ---- Where a call is heard: only a Call part's process, while its turn is granted, sets the card.
    {
        enum Route { NoRoute, Car, Handset };
        Plugin dialer(6, "d"), projector(5, "q");
        const auto route = [](Plugin& p, const char* part, Route r, const char* role = "") {
            return p.reason(QString("route %1 %2 %3").arg(part).arg(int(r)).arg(role).trimmed());
        };
        service.seen.clear();
        // It has not asked for its part yet (and the first word waits for the connection).
        CHECK(QTest::qWaitFor([&] { return route(dialer, "phone", Car) == UnknownService; }, 3000));
        const auto turn = dialer.request("phone", Gain);
        CHECK(turn.state == Pending && dialer.granted());
        CHECK(route(dialer, "phone", Car) == NoCard);           // no phone's card is there
        service.tell("card there");
        CHECK(route(dialer, "phone", NoRoute) == Invalid);
        CHECK(route(dialer, "phone", Car) == Ok && QTest::qWaitFor([&] { return service.seen.contains("route car\n"); }, 3000));
        CHECK(route(dialer, "phone", Handset) == Ok && QTest::qWaitFor([&] { return service.seen.contains("route handset\n"); }, 3000));
        service.tell("card bare");
        CHECK(route(dialer, "phone", Car) == AudioFailed);       // a card without the hands-free profile
        service.tell("card there");
        CHECK(projector.request("projection", Gain, 0, "Music").reason == Ok);
        CHECK(route(projector, "projection", Car, "Music") == UnknownService);  // not of the Call role
        CHECK(route(projector, "projection", Car, "Call") == UnknownService);   // the Call part, not asked for
        CHECK(radio->reason("route mpd 1") == UnknownService);   // another plugin's part
        service.seen.clear();
        CHECK(dialer.reason("release " + QString::number(turn.lease)) == Ok);
        CHECK(route(dialer, "phone", Car) == NotCompatible);      // its turn is over
        QTest::qWait(200);
        CHECK(!service.seen.contains("route "));                 // nothing was set by any of these
        // A part with several roles: the ask names its Call role, granted now.
        const auto call = projector.request("projection", Gain, 0, "Call");
        CHECK(call.reason == Ok && projector.granted());
        CHECK(route(projector, "projection", Car, "Call") == Ok && QTest::qWaitFor([&] { return service.seen.contains("route car\n"); }, 3000));
        CHECK(projector.reason("release " + QString::number(call.lease)) == Ok);
        service.tell("card none");
    }
    std::puts("PASS a call's route: only a Call part's process while its turn is granted sets the card; without one, no card");

    // ---- A call's mute, the car's own side (oFono's hands-free driver has none): only a Call part's process while its
    // turn is granted; every answer says it; it ends with the turn.
    {
        Plugin dialer(6, "m"), projector(5, "r");
        const auto mute = [](Plugin& p, const char* part, bool on, const char* role = "") {
            return p.ask(QString("mute %1 %2 %3").arg(part).arg(int(on)).arg(role).trimmed());
        };
        const auto said = [&](const char* what, int ms = 3000) { return QTest::qWaitFor([&] { return service.seen.contains(what); }, ms); };
        service.seen.clear();
        // It has not asked for its part yet (and the first word waits for the connection).
        CHECK(QTest::qWaitFor([&] { return mute(dialer, "phone", true).reason == UnknownService; }, 3000));
        auto turn = dialer.request("phone", Gain);
        CHECK(turn.state == Pending && dialer.granted() && !turn.muted);
        auto a = mute(dialer, "phone", true);
        CHECK(a.reason == Ok && a.muted && said("callmute on\n"));
        a = mute(dialer, "phone", true);  // asked again in the state it is in: the same
        CHECK(a.reason == Ok && a.muted);
        CHECK(dialer.ask("renew " + QString::number(turn.lease)).muted);  // every answer to it says so
        const auto music = projector.request("projection", Gain, 0, "Music");
        CHECK(music.reason == Ok && !projector.ask("renew 0").muted);  // not its call
        CHECK(mute(projector, "projection", true, "Music").reason == UnknownService);  // not of the Call role
        CHECK(mute(projector, "projection", true, "Call").reason == UnknownService);   // the Call part, not asked for
        CHECK(radio->reason("mute mpd 1") == UnknownService);                         // another plugin's part
        CHECK(projector.reason("release " + QString::number(music.lease)) == Ok);
        a = mute(dialer, "phone", false);
        CHECK(a.reason == Ok && !a.muted && said("callmute off\n"));
        // Its turn given back: heard again, and no mute without a turn.
        CHECK(mute(dialer, "phone", true).muted);
        service.seen.clear();
        const auto given = dialer.ask("release " + QString::number(turn.lease));
        CHECK(given.reason == Ok && !given.muted && dialer.hears(Released, NoNotice, GivenBack) && said("callmute off\n"));  // its own answer says so
        CHECK(mute(dialer, "phone", true).reason == NotCompatible);
        QTest::qWait(200);
        CHECK(!service.seen.contains("callmute on"));
        // A turn that runs out.
        turn = dialer.request("phone", GainTransient, 1000);
        CHECK(turn.state == Pending && dialer.granted() && mute(dialer, "phone", true).muted);
        service.seen.clear();
        CHECK(said("callmute off\n", 5000) && !dialer.ask("renew " + QString::number(turn.lease)).muted);
        CHECK(QTest::qWaitFor([&] { return !dialer.told.isEmpty(); }, 3000));  // what it was told of its turn's end
        dialer.told.clear();
        // Its process gone.
        turn = dialer.request("phone", Gain);
        CHECK(turn.state == Pending && dialer.granted() && mute(dialer, "phone", true).muted);
        service.seen.clear();
        dialer.kill();
        CHECK(said("callmute off\n", 8000));
    }
    std::puts("PASS a call's mute: only a Call part's process while its turn is granted; every answer says it; it ends with the turn");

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
        CHECK(service.seen.contains("callmute off\n"));  // a restarted service: no call muted
        service.tell("play mpd.service");
        CHECK(radio->reason("renew " + lease) == UnknownLease && service.heard("mpd.service", 0));
        radio->revision = 0;
        radio->told.clear();
        CHECK(radio->request("mpd", Gain).state == Pending && radio->granted() && service.heard("mpd.service", 1));
    }
    std::puts("PASS a busy service does nothing late; one policy for both ports; a new service knows no old lease");

    // ---- A call's mute over the service's restart: fail closed. A marker, on the disk before the answer says muted, keeps
    // the call muted until the Call holder takes its turn again and says (or gives it back), no Call turn within 10 s,
    // or no call's microphone left. Without the marker: unmuted at the start.
    {
        Plugin dialer(6, "k");
        const auto mute = [&](bool on) { return dialer.ask(QString("mute phone %1").arg(int(on))); };
        const auto said = [&](const char* what, int ms = 3000) { return QTest::qWaitFor([&] { return service.seen.contains(what); }, ms); };
        const auto turn = [&] {  // a new service: a new turn
            dialer.revision = 0;
            dialer.told.clear();
            const auto t = dialer.request("phone", Gain);
            return t.state == Pending && dialer.granted() ? t.lease : 0;
        };
        const auto unmarked = [&] {  // the marker goes just after the unmute is set
            return QTest::qWaitFor([&] { return !QFile::exists(marker); }, 1000);
        };
        const auto restart = [&] {
            service.kill();
            return service.start() && service.seen.contains("callmute on\n") && !service.seen.contains("callmute off");
        };
        CHECK(!QFile::exists(marker));
        quint64 lease = 0;
        CHECK(QTest::qWaitFor([&] { return (lease = turn()) != 0; }, 5000));
        auto a = mute(true);
        CHECK(a.reason == Ok && a.muted && QFile::exists(marker));  // there when the answer comes
        a = mute(false);
        CHECK(a.reason == Ok && !a.muted && !QFile::exists(marker));
        CHECK(mute(true).muted && QFile::exists(marker));  // its turn given back: unmuted, and the marker goes
        CHECK(dialer.reason("release " + QString::number(lease)) == Ok && dialer.hears(Released, NoNotice, GivenBack) && unmarked());
        dialer.revision = 0;
        CHECK((lease = turn()) != 0);
        // (a) The holder takes its turn again and says off.
        CHECK(mute(true).muted && restart());
        QTest::qWait(500);
        CHECK(!service.seen.contains("callmute off") && QFile::exists(marker));
        lease = turn();
        CHECK(lease && dialer.ask("renew " + QString::number(lease)).muted);  // it is told it is muted
        QTest::qWait(300);
        CHECK(!service.seen.contains("callmute off"));                        // kept until it says
        a = mute(false);
        CHECK(a.reason == Ok && !a.muted && said("callmute off\n") && unmarked());
        // (a) It takes its turn again and says on: a mute as any; then off.
        CHECK(mute(true).muted && restart());
        CHECK((lease = turn()) != 0);
        a = mute(true);
        CHECK(a.reason == Ok && a.muted && QFile::exists(marker));
        QTest::qWait(300);
        CHECK(!service.seen.contains("callmute off"));
        service.seen.clear();
        CHECK(!mute(false).muted && said("callmute off\n") && unmarked());
        // (a) It takes its turn again and gives it back.
        CHECK(mute(true).muted && restart());
        CHECK((lease = turn()) != 0);
        CHECK(dialer.reason("release " + QString::number(lease)) == Ok && said("callmute off\n") && unmarked());
        // (b) No Call turn within 10 s; a marker that is empty reads as muted, too.
        dialer.kill();
        service.kill();
        CHECK(write(marker, ""));
        CHECK(service.start() && service.seen.contains("callmute on\n"));
        QTest::qWait(8000);
        CHECK(!service.seen.contains("callmute off") && QFile::exists(marker));
        CHECK(said("callmute off\n", 4000) && unmarked());
        // (c) No call's microphone left; a broken marker reads as muted.
        service.kill();
        CHECK(write(marker, "\x01\x02"));
        CHECK(service.start() && service.seen.contains("callmute on\n"));
        service.tell("callnodes unknown");  // the graph not known yet: kept
        QTest::qWait(500);
        CHECK(!service.seen.contains("callmute off"));
        service.tell("callnodes none");
        CHECK(said("callmute off\n") && unmarked());
        // Without the marker: unmuted at the start.
        service.kill();
        CHECK(service.start() && service.seen.contains("callmute off\n") && !service.seen.contains("callmute on"));
    }
    std::puts("PASS a call's mute over the service's restart: kept by its marker until the holder says or gives its turn back, no turn in 10 s, or no call's microphone; none without");
    return 0;
}
