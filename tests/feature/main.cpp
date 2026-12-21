#include "Backend.h"
#include "Registry.h"
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QQuickItem>
#include <cstdio>

#define CHECK(condition) do { if (!(condition)) { \
    qCritical() << "Failed at" << __LINE__ << #condition; return 1; \
} } while (false)

// Implemented in radio_fixture.cc using the pinned NativeControls composition.
bool readRadio(const ivx::radio::Request&, ivx::radio::Snapshot&);

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 3);
    QFile file(argv[2]);
    CHECK(file.open(QIODevice::ReadOnly));
    const auto manifest = QJsonDocument::fromJson(file.readAll()).object();
    CHECK(manifest.value("id") == "radio");

    // The NativeControls fixture starts at 100 ns. Advance its logical
    // clock explicitly so no wall-time timer competes with simulated time.
    uint64_t now = 100;
    ivx::Registry registry;
    CHECK(registry.discover(argv[1], manifest));
    auto model = std::make_unique<ivx::radio::Backend>(
        ivx::radio::Request{4, 7, 2, 1}, [&] { return now; });
    auto* backend = model.get();
    CHECK(registry.initialize("radio", std::move(model)));
    auto* panel = registry.activate("radio");
    CHECK(panel);
    auto shown = [&] { return panel->property("shown").toString(); };
    CHECK(shown() == "Unavailable");

    ivx::radio::Snapshot snapshot{};
    CHECK(readRadio(backend->request(), snapshot));
    CHECK(snapshot.reason == system_ivxapi_Reason_Reason_OK);
    CHECK(snapshot.frequency_hz == 100900000);
    CHECK(snapshot.observed_ns == now && snapshot.valid_until_ns == 200);
    auto foreign = snapshot;
    foreign.profile_session++;
    CHECK(!backend->accept(foreign));
    CHECK(shown() == "Unavailable");
    CHECK(backend->accept(snapshot));
    CHECK(shown() == "100.9 MHz");

    now = 101;
    auto stale = snapshot;
    stale.stream_sequence++;
    stale.frequency_hz = 99500000;
    CHECK(!backend->accept(stale));
    stale.state_revision--;
    CHECK(!backend->accept(stale));
    auto replay = snapshot;
    replay.observed_ns = now;
    replay.valid_until_ns = 500;
    CHECK(!backend->accept(replay));
    CHECK(shown() == "100.9 MHz");

    now = 205;
    backend->expire();
    CHECK(shown() == "Unavailable");
    replay.observed_ns = 200;  // A fresh sample queued before the late expiry callback.
    CHECK(!backend->accept(replay));
    replay.stream_sequence++;
    CHECK(backend->accept(replay));
    CHECK(shown() == "100.9 MHz");
    now = 206;
    backend->invalidate();
    CHECK(shown() == "Unavailable");
    CHECK(!backend->accept(replay));
    replay.stream_sequence++;
    CHECK(!backend->accept(replay));
    replay.observed_ns = now;
    CHECK(backend->accept(replay));
    backend->revoke();
    replay.stream_sequence++;
    CHECK(!backend->accept(replay));
    CHECK(shown() == "Unavailable");
    CHECK(registry.remove("radio"));
    std::puts("PASS Theia Radio read, scoped QML, stale, replay, loss, expiry, revocation");
}
