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

    // A launcher can subscribe only to Core. Drain the activation event
    // before watching for data changes with the lifecycle fixed at Active.
    QCoreApplication::processEvents();
    QList<bool> availability;
    const auto subscription = QObject::connect(&registry, &ivx::Registry::changed, &app, [&] {
        availability.append(registry.available("radio"));
    });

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

    CHECK(QTest::qWaitFor([&] { return availability == QList<bool>{true}; }, 1000));
    now = 101;
    // VAL-IT31 (its revisions): a state of an older revision is not shown.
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
    CHECK(availability.size() == 1);  // Queued even for a direct expiry.
    QCoreApplication::processEvents();
    CHECK((availability == QList<bool>{true, false}));
    CHECK(registry.state("radio") == ivx::Registry::State::Active);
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
    replay.state_revision++;
    CHECK(projection->accept(replay));

    // Errors share the provider stream. Reject an old sequence, old
    // revision, expired or future error without erasing a newer good value.
    auto negative = replay;
    negative.reason = system_ivxapi_Reason_Reason_UNAVAILABLE;
    negative.frequency_hz = 0;
    negative.stream_sequence--;
    CHECK(!projection->accept(negative) && projection->available());
    negative.stream_sequence = replay.stream_sequence + 1;
    negative.state_revision--;
    CHECK(!projection->accept(negative) && projection->available());
    negative.state_revision = replay.state_revision;
    negative.observed_ns = now - 1;
    CHECK(!projection->accept(negative) && projection->available());
    negative.observed_ns = now;
    negative.valid_until_ns = now;
    CHECK(!projection->accept(negative) && projection->available());
    negative.valid_until_ns = 500;
    negative.observed_ns = now + 1;
    CHECK(!projection->accept(negative) && projection->available());
    negative.observed_ns = now;
    QCoreApplication::processEvents();
    availability.clear();
    CHECK(!projection->accept(negative) && !projection->available());
    CHECK(shown() == "Unavailable");
    QCoreApplication::processEvents();
    CHECK(availability == QList<bool>{false});
    replay.stream_sequence = negative.stream_sequence;
    CHECK(!projection->accept(replay));  // A negative consumes its sequence.
    replay.stream_sequence++;
    auto conflict = replay;
    conflict.frequency_hz++;
    CHECK(!projection->accept(conflict));
    CHECK(projection->accept(replay));
    CHECK(!projection->accept(negative) && shown() == "100.9 MHz");
    QCoreApplication::processEvents();
    CHECK((availability == QList<bool>{false, true}));
    CHECK(registry.state("radio") == ivx::Registry::State::Active);
    QObject::disconnect(subscription);
    std::puts("PASS ordered negative observations, recovery and queued registry availability");
    projection->revoke();
    replay.stream_sequence++;
    CHECK(!projection->accept(replay));
    CHECK(shown() == "Unavailable");
    CHECK(registry.deactivate("radio"));
    CHECK(QTest::qWaitFor([&] { return registry.state("radio") == ivx::Registry::State::Registered; }, 2000));
    CHECK(!panel && !projection);
    CHECK(registry.remove("radio"));
    ivx::radio::Snapshot after{};
    CHECK(readRadio(scope, after));
    CHECK(after.reason == system_ivxapi_Reason_Reason_OK && after.frequency_hz == snapshot.frequency_hz);
    CHECK(after.service_epoch == snapshot.service_epoch && after.provider_session == snapshot.provider_session);
    std::puts("PASS Theia Radio read through child, scoped QML, stale, replay, loss, expiry, revocation");
    std::puts("PASS same Theia provider answers after feature teardown");
}
