// M0-AC05, the interactive native path: a rotary turn in a Qt window, through
// L8's binding and the Shell on Theia mailboxes, to a request at the radio
// double, and its authoritative result in the radio feature's own panel.
//
//   dial_host <libradio-app.so> <manifest.json> <radio-backend> [--interactive | --shortcut | --presenter <presenter>]
//   dial_host --lines
//
// --interactive: a window; the wheel or the up and down keys are the rotary.
// --shortcut: the control. The presenter shows the requested frequency at
// once, and the checks must catch it.
// --presenter: PLT-COM-T03. "Native Qt/C++ fake Presenter: opposite arrival orders,
// changed option, stale click, reconnect and native survival; preserve AC05
// interactive dial-to-radio."
// --lines: no radio; another process offers and answers (Lines.h).
#include "Offer.h"
#include "Projection.h"
#include "Registry.h"
#include "bridge.hh"
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QWheelEvent>
#include <QtCore/qtestsupport_core.h>
#include <cstdio>
#include <signal.h>

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "FAIL %s:%d %s (shown: %s)\n", __func__, __LINE__, #condition, \
                 qPrintable(shown())); return 1; \
} } while (false)

class Presses : public QObject {
    Q_OBJECT
public:
    std::function<void(int, const QString&)> then;
public slots:
    void press(int painted, const QString& option) { then(painted, option); }
};

// The Presenter's process on one side, L8's Choices on the other, and what the screen makes of both (Offer).
class Presented : public QObject {
public:
    using Choices = ivx::experience::Choices;
    uint64_t now = 1000;
    ivx::experience::Offer offer{[this] { return now; }};
    std::vector<std::string> carried;  // what a service was told to do
    Choices choices{7, [this] { return now; }, [this](const auto& c, const auto& p) { carried.push_back(c.id + " " + p.option); }};
    std::vector<ivx::experience::View> came;  // each view that came by the line, taken or not
    int refused = 0, junk = 0;
    std::vector<ivx::experience::Admission> answers;
    uint64_t line = 0;

    Presented(QQuickItem* window, QString program) : program_(std::move(program)) {
        choices.profile("ada");
        offer.profile("ada");
        offer.policy(3);
        QQmlComponent source(&engine_);
        source.setData(R"(import QtQuick
            Item {  // test only: the options as they are, nothing of the car's look
                id: root
                property var options: []
                property int painted
                signal pressed(int painted, string option)
                y: 130; width: 220; height: 40
                Repeater {
                    model: root.options
                    Rectangle {
                        required property string modelData
                        required property int index
                        x: index * 110; width: 100; height: 40; color: "#444444"
                        Text { anchors.centerIn: parent; color: "white"; text: parent.modelData }
                        MouseArea { anchors.fill: parent; onClicked: root.pressed(root.painted, parent.modelData) }
                    }
                }
            })", {});
        face_.reset(qobject_cast<QQuickItem*>(source.create()));
        if (!face_) qFatal("%s", qPrintable(source.errorString()));
        face_->setParentItem(window);
        presses_.then = [this](int painted, const QString& option) { press(painted, option); };
        // A press waits in the queue, as one that comes from the compositor's thread does: the face may be another by then.
        connect(face_.get(), SIGNAL(pressed(int,QString)), &presses_, SLOT(press(int,QString)), Qt::QueuedConnection);
    }
    bool start(const QString& session) {
        process_ = std::make_unique<QProcess>();
        line = offer.connected();
        auto* from = process_.get();
        connect(from, &QProcess::readyReadStandardOutput, this, [this, from, on = line] {
            while (from->canReadLine()) take(from->readLine(), on);
        });
        connect(from, &QProcess::finished, this, [this] { offer.lost(); paint(); });
        from->start(program_, {session});
        return from->waitForStarted(StartLimit);
    }
    void tell(const QByteArray& what) { process_->write(what + "\n"); }
    bool says(const QByteArray& what, int ms = 3000) {  // and it has been heard
        const auto before = came.size();
        tell(what);
        if (QTest::qWaitFor([&] { return came.size() != before || ended(); }, ms) && came.size() == before + 1) return true;
        qCritical() << "the Presenter does not say" << what << (ended() ? "it has ended:" : "it runs;") << process_->exitStatus() << process_->exitCode();
        return false;
    }
    // Its first word: until then it may still be starting, which is no measurement. Below run.sh's 30 s.
    static constexpr int StartLimit = 20000;
    qint64 pid() const { return process_->processId(); }
    bool ended() const { return process_->state() == QProcess::NotRunning; }
    // L8 decides about a view: its choice is open from then on.
    ivx::experience::Decided decide(ivx::experience::Subject of, std::vector<std::string> options) {
        ivx::experience::Decided d{std::move(of), ++number_, "c" + std::to_string(number_), 7, now + 10000, std::move(options)};
        if (!choices.offer({d.choice, "navigation", 7, "ada", d.until, d.options}).admitted) qFatal("L8 did not take it");
        return d;
    }
    bool tellDecision(const ivx::experience::Decided& d) {
        const bool took = offer.decided(d);
        paint();
        return took;
    }
    ivx::experience::Subject of(uint64_t revision, const std::string& session = "one") const { return {line, "where", session, "trip", "ada", 3, revision}; }
    void take(const QByteArray& text, uint64_t on) {
        const auto o = QJsonDocument::fromJson(text).object();
        if (o.isEmpty()) return void(++junk);
        auto v = viewOf(o, on);
        came.push_back(v);
        refused += !offer.view(std::move(v));
        paint();
    }
    static ivx::experience::View viewOf(const QJsonObject& o, uint64_t on) {
        const auto word = [&](const char* key) { return o[key].toString().toStdString(); };
        ivx::experience::View v{{on, word("presentation"), word("session"), word("activity"), word("profile"), uint64_t(o["policy"].toInteger()), uint64_t(o["revision"].toInteger())}, word("text"), {}};
        for (const auto& one : o["options"].toArray()) {
            const auto option = one.toObject();
            v.options.push_back({option["id"].toString().toStdString(), option["text"].toString().toStdString()});
        }
        return v;
    }
    void paint() {
        QStringList options;
        const auto* f = offer.face();
        if (f) for (const auto& one : f->view.options) options << QString::fromStdString(one.id);
        face_->setProperty("painted", f ? int(f->painted) : 0);
        face_->setProperty("options", options);
    }
    QStringList shownOptions() const { return face_->property("options").toStringList(); }
    QString shown() const { return shownOptions().join(' '); }
    // Where that option is on the screen.
    QPointF at(int option) const { return face_->mapToScene({option * 110. + 50, 20}); }

    void press(int painted, const QString& option) {
        const auto pick = offer.press(uint64_t(painted), option.toStdString(), ivx::experience::By::Touch);
        ++presses;
        if (pick) answers.push_back(choices.choose(*pick));
        paint();
    }

    int presses = 0;  // those that came out of the queue

private:
    Presses presses_;
    QString program_;
    QQmlEngine engine_;
    std::unique_ptr<QQuickItem> face_;
    std::unique_ptr<QProcess> process_;
    uint64_t number_ = 0;
};

#include "Lines.h"

namespace {

// The rotary (test-only): wheel notches and arrow keys become the device's
// numbered detents. It knows nothing of radio, binding or frequency.
class Rotary final : public QObject {
public:
    std::function<void(uint64_t sequence, int detents)> turned;
    uint64_t sequence = 10;

    bool eventFilter(QObject*, QEvent* event) override {
        int detents = 0;
        if (event->type() == QEvent::Wheel)
            detents = static_cast<QWheelEvent*>(event)->angleDelta().y() / 120;
        else if (event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent*>(event)->key();
            detents = key == Qt::Key_Up ? 1 : key == Qt::Key_Down ? -1 : 0;
        }
        if (!detents) return false;
        turned(++sequence, detents);
        return true;
    }
};

class Host {
public:
    explicit Host(bool shortcut) : shortcut_(shortcut) {
        rotary_.turned = [this](uint64_t sequence, int detents) {
            present(ivx_dial::turn(sequence, detents));
        };
        window_.resize(480, 200);
        window_.setColor("#101010");
        window_.setTitle("IVX dial (simulated radio)");
        window_.installEventFilter(&rotary_);
    }
    ~Host() { ivx_dial::stop(); }

    int load(char** argv) {
        QFile file(argv[2]);
        CHECK(file.open(QIODevice::ReadOnly));
        const auto manifest = QJsonDocument::fromJson(file.readAll()).object();
        ivx_dial::reset();
        const auto shell = ivx_dial::shell();
        now_ = shell.now;
        const auto& s = shell.station;
        auto model = std::make_unique<ivx::radio::Projection>(
            ivx::radio::Request{s.service_epoch, s.provider_session, s.profile_session, s.target},
            [this] { return now_; });
        projection_ = model.get();
        CHECK(registry_.discover(argv[1], argv[3], manifest));
        CHECK(registry_.initialize("radio", {"Radio.Snapshot"}, std::move(model)));
        CHECK(QTest::qWaitFor([&] { return registry_.state("radio") == ivx::Registry::State::Ready; }, 4000));
        panel_ = registry_.activate("radio");
        CHECK(panel_);
        panel_->setParentItem(window_.contentItem());
        panel_->setSize(window_.size());
        window_.show();
        present(shell);
        CHECK(settle("100.9 MHz"));
        return 0;
    }

    int check() {
        // A turn in the window: one request, confirmed, and the panel shows
        // the station of the revision the outcome names.
        wheel(1);
        auto shell = ivx_dial::shell();
        CHECK(ivx_dial::tunes() == 1);
        CHECK(shell.phase == system_ivxapi_Phase_Phase_CONFIRMED && !shell.pending);
        CHECK(shell.effect_revision == shell.station.state_revision);
        CHECK(settle("101.1 MHz"));
        std::puts("PASS a turn reaches the radio once and its confirmed result is shown");

        // The other direction, by key.
        QKeyEvent key(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
        QCoreApplication::sendEvent(&window_, &key);
        CHECK(ivx_dial::tunes() == 2);
        CHECK(settle("100.9 MHz"));
        std::puts("PASS a turn back is confirmed and shown");

        // Late: the device repeats a detent already taken.
        present(ivx_dial::turn(rotary_.sequence, 1));
        CHECK(ivx_dial::tunes() == 2);
        CHECK(stays("100.9 MHz"));
        std::puts("PASS a repeated turn sends nothing and moves nothing");

        // VAL-IT04. Unconfirmed: accepted by the radio, no effect observed.
        ivx_dial::withhold_effects();
        wheel(1);
        shell = ivx_dial::shell();
        CHECK(ivx_dial::tunes() == 3);
        CHECK(shell.phase == system_ivxapi_Phase_Phase_ACKNOWLEDGED && shell.pending);
        CHECK(shell.requested_hz == 101100000);
        CHECK(stays("100.9 MHz"));
        std::puts("PASS an acknowledged request does not move the frequency");
        present(ivx_dial::provider_deadline());
        shell = ivx_dial::shell();
        CHECK(shell.phase == system_ivxapi_Phase_Phase_UNCONFIRMED && !shell.pending);
        CHECK(settle("Unavailable"));
        CHECK(ivx_dial::tunes() == 3);  // and it is not sent again
        std::puts("PASS an unconfirmed request withdraws the station and never shows the requested one");
        return 0;
    }

    // Late, on a composition of its own: a turn after the grant has ended.
    int checkEndedGrant() {
        const auto shell = ivx_dial::expire_grant();
        CHECK(shell.now == shell.station.valid_until_ns);
        present(shell);
        CHECK(settle("Unavailable"));
        wheel(1);
        CHECK(ivx_dial::tunes() == 0);
        CHECK(stays("Unavailable"));
        std::puts("PASS a turn after the grant's end sends nothing and shows nothing");
        return 0;
    }

    int checkPresenter(const QString& program) {
        const auto radio = [&](int notches, const char* station) { wheel(notches); return settle(station); };
        const auto touch = [&](const QPointF& at) {
            for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                QMouseEvent event(type, at, window_.mapToGlobal(at), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(&window_, &event);
            }
        };
        // Before there is any Presenter.
        const auto runs = registry_.state("radio");
        CHECK(radio(1, "101.1 MHz") && ivx_dial::tunes() == 1);
        Presented nina(window_.contentItem(), program);
        const auto pressed = [&] { const int n = nina.presses; return QTest::qWaitFor([&] { return nina.presses == n + 1; }, 2000); };

        // The view first, then the decision.
        CHECK(nina.start("one") && nina.says("show", Presented::StartLimit) && nina.shown().isEmpty());
        touch({50, 150});
        CHECK(stays("101.1 MHz") && nina.presses == 0);
        CHECK(nina.tellDecision(nina.decide(nina.of(1), {"home", "lake"})) && nina.shown() == "home lake");
        touch(nina.at(1));
        CHECK(pressed() && nina.carried == std::vector<std::string>{"c1 lake"} && nina.shown().isEmpty());
        // The decision first, then the view.
        CHECK(nina.tellDecision(nina.decide(nina.of(2), {"home", "lake"})) && nina.shown().isEmpty());
        CHECK(nina.says("show") && nina.shown() == "home lake");
        std::puts("PASS PLT-COM-T03 opposite arrival orders: options to press only when the view and its decision are both there");

        // The options change, and the finger was down on the ones before.
        touch(nina.at(0));  // "home", which the next ones have too
        CHECK(nina.presses == 1);  // in the queue
        const auto took = nina.presses;
        nina.take(R"({"presentation": "where", "session": "one", "activity": "trip", "profile": "ada", "policy": 3, "revision": 3, "options": [{"id": "home"}, {"id": "work"}]})", nina.line);
        CHECK(nina.presses == took && nina.shown().isEmpty());
        CHECK(nina.tellDecision(nina.decide(nina.of(3), {"home", "work"})) && nina.shown() == "home work");
        CHECK(pressed() && nina.carried.size() == 1 && nina.shown() == "home work");  // the late press took nothing, and did not take the new face away
        std::puts("PASS PLT-COM-T03 stale click: a press on options that are no longer there tells no service anything");
        CHECK(nina.says("show") && nina.refused == 1 && nina.shown() == "home work");  // its own third, late
        CHECK(nina.says("change") && nina.shown().isEmpty());
        touch({50, 150});
        CHECK(stays("101.1 MHz") && nina.presses == 2);
        CHECK(nina.tellDecision(nina.decide(nina.of(4), {"home", "work"})) && nina.shown() == "home work");
        CHECK(nina.says("late") && nina.refused == 2 && nina.shown() == "home work");
        nina.tell("junk");
        CHECK(QTest::qWaitFor([&] { return nina.junk == 1; }, 2000) && nina.shown() == "home work");
        touch(nina.at(1));
        CHECK(pressed() && nina.carried == (std::vector<std::string>{"c1 lake", "c4 work"}) && nina.answers.back().admitted);
        std::puts("PASS PLT-COM-T03 changed option: the options go until they are decided anew, and a late view does not bring the old ones back");

        // The dial is the radio's all the while, with options up, with the Presenter hung, and with it dead.
        CHECK(nina.tellDecision(nina.decide(nina.of(5), {"home", "work"})) && nina.says("show") && nina.shown() == "home work");
        CHECK(radio(-1, "100.9 MHz") && ivx_dial::tunes() == 2 && nina.shown() == "home work");
        CHECK(::kill(pid_t(nina.pid()), SIGSTOP) == 0 && radio(1, "101.1 MHz") && ivx_dial::tunes() == 3);
        touch(nina.at(0));  // and dies with a press of the person's in the queue
        const auto before = nina.decide(nina.of(6), {"home", "work"});  // and a decision on its way
        CHECK(::kill(pid_t(nina.pid()), SIGKILL) == 0);
        nina.offer.lost();
        CHECK(pressed() && nina.carried.size() == 2);
        CHECK(QTest::qWaitFor([&] { return nina.ended(); }, 3000) && nina.shown().isEmpty());
        CHECK(radio(-1, "100.9 MHz") && ivx_dial::tunes() == 4);
        CHECK(registry_.state("radio") == runs);
        std::puts("PASS PLT-COM-T03 native survival: with the Presenter hung and with it dead a turn of the dial tunes the radio, once, and is shown");

        // There again.
        CHECK(nina.start("two") && nina.says("show", Presented::StartLimit) && nina.shown().isEmpty());
        CHECK(!nina.tellDecision(before) && nina.shown().isEmpty());
        CHECK(nina.tellDecision(nina.decide(nina.of(1, "one"), {"home", "lake"})) && nina.shown().isEmpty());  // about the dead one's
        CHECK(nina.tellDecision(nina.decide(nina.of(1, "two"), {"home", "lake"})) && nina.shown() == "home lake");
        CHECK(!QTest::qWaitFor([&] { return nina.carried.size() != 2; }, 300));  // nothing of before is pressed for the person
        touch(nina.at(0));
        CHECK(pressed() && nina.carried.size() == 3 && QString::fromStdString(nina.carried.back()).endsWith(" home"));
        CHECK(radio(1, "101.1 MHz") && ivx_dial::tunes() == 5);
        std::puts("PASS PLT-COM-T03 reconnect: its new view and a new decision, both; nothing chosen before is done again");
        return 0;
    }

private:
    QString shown() const { return panel_ ? panel_->property("shown").toString() : QString(); }

    // What the Shell holds goes to the production projection as it is. There
    // is no rule here: validity, order and scope are the projection's, and
    // when the station changes is the Shell's.
    void present(const ivx_dial::Shell& shell) {
        now_ = shell.now;
        projection_->expire();
        auto station = shell.station;
        if (shortcut_ && shell.pending) {
            station.frequency_hz = shell.requested_hz;
            ++station.state_revision;
            ++station.stream_sequence;
        }
        if (station.reason == system_ivxapi_Reason_Reason_OK) projection_->inject(station);
        else projection_->invalidate();
    }

    void wheel(int notches) {
        const QPointF at(window_.width() / 2., window_.height() / 2.);
        QWheelEvent event(at, at, {}, {0, 120 * notches}, Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&window_, &event);
    }

    // The sample goes through the feature's own process and back.
    bool settle(const QString& text) {
        return QTest::qWaitFor([&] { return shown() == text; }, 2000);
    }
    bool stays(const QString& text) {
        return !QTest::qWaitFor([&] { return shown() != text; }, 300);
    }

    const bool shortcut_;
    uint64_t now_ = 0;
    ivx::Registry registry_;
    QQuickWindow window_;
    Rotary rotary_;
    QPointer<ivx::radio::Projection> projection_;
    QPointer<QQuickItem> panel_;
};

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if (argc == 2 && QByteArray(argv[1]) == "--lines") return Lines().run();
    const QByteArray mode = argc >= 5 ? argv[4] : "";
    if (argc == 6 && mode == "--presenter") {
        Host host(false);
        if (const int failed = host.load(argv)) return failed;
        return host.checkPresenter(argv[5]);
    }
    if (argc < 4 || argc > 5 || (argc == 5 && mode != "--interactive" && mode != "--shortcut")) {
        std::fputs("usage: dial_host <app.so> <manifest.json> <backend> [--interactive|--shortcut|--presenter <presenter>]\n       dial_host --lines\n", stderr);
        return 2;
    }
    {
        Host host(mode == "--shortcut");
        if (const int failed = host.load(argv)) return failed;
        if (mode == "--interactive") return app.exec();
        if (const int failed = host.check()) return failed;
    }
    Host host(mode == "--shortcut");
    if (const int failed = host.load(argv)) return failed;
    return host.checkEndedGrant();
}

#include "main.moc"
