// M0-AC05, the interactive native path: a rotary turn in a Qt window, through
// L8's binding and the Shell on Theia mailboxes, to a request at the radio
// double, and its authoritative result in the radio feature's own panel.
//
//   dial_host <libradio-app.so> <manifest.json> <radio-backend> [--interactive | --shortcut]
//
// --interactive: a window; the wheel or the up and down keys are the rotary.
// --shortcut: the control. The presenter shows the requested frequency at
// once, and the checks must catch it.
#include "Projection.h"
#include "Registry.h"
#include "bridge.hh"
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QWheelEvent>
#include <QtCore/qtestsupport_core.h>
#include <cstdio>

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "FAIL %s:%d %s (shown: %s)\n", __func__, __LINE__, #condition, \
                 qPrintable(shown())); return 1; \
} } while (false)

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

        // Unconfirmed: accepted by the radio, no effect observed.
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
    const QByteArray mode = argc == 5 ? argv[4] : "";
    if (argc < 4 || argc > 5 || (argc == 5 && mode != "--interactive" && mode != "--shortcut")) {
        std::fputs("usage: dial_host <app.so> <manifest.json> <backend> [--interactive|--shortcut]\n", stderr);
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
