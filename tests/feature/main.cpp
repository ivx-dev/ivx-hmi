#include "Projection.h"
#include "Registry.h"
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QPointer>
#include <QQuickItem>
#include <QScopeGuard>
#include <QtCore/qtestsupport_core.h>
#include <cstdio>

#define CHECK(condition) do { if (!(condition)) { \
    qCritical() << "Failed at" << __LINE__ << #condition; return 1; \
} } while (false)

// Implemented in radio_fixture.cc using the pinned NativeControls composition.
void startRadio();
void stopRadio();
bool readRadio(const ivx::radio::Request&, ivx::radio::Snapshot&);

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 4);
    QFile file(argv[2]);
    CHECK(file.open(QIODevice::ReadOnly));
    const auto manifest = QJsonDocument::fromJson(file.readAll()).object();
    CHECK(manifest.value("id") == "radio");

    // The NativeControls fixture starts at 100 ns. Advance its logical
    // clock explicitly so no wall-time timer competes with simulated time.
    uint64_t now = 100;
    const ivx::radio::Request scope{4, 7, 2, 1};
    startRadio();
    const auto stop = qScopeGuard([] { stopRadio(); });
    ivx::Registry registry;
    CHECK(registry.discover(argv[1], argv[3], manifest));
    auto model = std::make_unique<ivx::radio::Projection>(
        scope, [&] { return now; });
    QPointer<ivx::radio::Projection> projection = model.get();
    CHECK(registry.initialize("radio", {"Radio.Snapshot"}, std::move(model)));
    CHECK(QTest::qWaitFor([&] { return registry.state("radio") == ivx::Registry::State::Ready; }, 4000));
    QPointer<QQuickItem> panel = registry.activate("radio");
    CHECK(panel);
    auto shown = [&] { return panel->property("shown").toString(); };
    CHECK(shown() == "Unavailable");

    ivx::radio::Snapshot snapshot{};
    CHECK(readRadio(projection->request(), snapshot));
    CHECK(snapshot.reason == system_ivxapi_Reason_Reason_OK);
    CHECK(snapshot.frequency_hz == 100900000);
    CHECK(snapshot.observed_ns == now && snapshot.valid_until_ns == 200);
    auto foreign = snapshot;
    foreign.profile_session++;
    CHECK(!projection->accept(foreign));
    CHECK(shown() == "Unavailable");
    projection->inject(snapshot);
    CHECK(QTest::qWaitFor([&] { return panel && shown() == "100.9 MHz"; }, 1000));
    CHECK(shown() == "100.9 MHz");

    now = 101;
    auto stale = snapshot;
    stale.stream_sequence++;
    stale.frequency_hz = 99500000;
    CHECK(!projection->accept(stale));
    stale.state_revision--;
    CHECK(!projection->accept(stale));
    auto replay = snapshot;
    replay.observed_ns = now;
    replay.valid_until_ns = 500;
    CHECK(!projection->accept(replay));
    CHECK(shown() == "100.9 MHz");

    now = 205;
    projection->expire();
    CHECK(shown() == "Unavailable");
    replay.observed_ns = 200;  // A fresh sample queued before the late expiry callback.
    CHECK(!projection->accept(replay));
    replay.stream_sequence++;
    CHECK(projection->accept(replay));
    CHECK(shown() == "100.9 MHz");
    now = 206;
    projection->invalidate();
    CHECK(shown() == "Unavailable");
    CHECK(!projection->accept(replay));
    replay.stream_sequence++;
    CHECK(!projection->accept(replay));
    replay.observed_ns = now;
    CHECK(projection->accept(replay));
    projection->revoke();
    replay.stream_sequence++;
    CHECK(!projection->accept(replay));
    CHECK(shown() == "Unavailable");
    CHECK(registry.deactivate("radio"));
    CHECK(!panel && !projection);
    CHECK(QTest::qWaitFor([&] { return registry.state("radio") == ivx::Registry::State::Registered; }, 2000));
    CHECK(registry.remove("radio"));
    ivx::radio::Snapshot after{};
    CHECK(readRadio(scope, after));
    CHECK(after.reason == system_ivxapi_Reason_Reason_OK && after.frequency_hz == snapshot.frequency_hz);
    CHECK(after.service_epoch == snapshot.service_epoch && after.provider_session == snapshot.provider_session);
    std::puts("PASS Theia Radio read through child, scoped QML, stale, replay, loss, expiry, revocation");
    std::puts("PASS same Theia provider answers after feature teardown");
}
