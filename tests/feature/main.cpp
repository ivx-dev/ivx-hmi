#include "Backend.h"
#include "Registry.h"
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTimer>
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
    ivx::Registry registry;
    auto wrong = manifest;
    wrong["contractSha256"] = "incompatible";
    CHECK(!registry.load(argv[1], wrong));
    wrong = manifest;
    wrong["profile"] = "production";
    CHECK(!registry.load(argv[1], wrong));
    auto* feature = registry.load(argv[1], manifest);
    CHECK(feature);
    CHECK(!registry.load(argv[1], manifest));

    ivx::radio::Backend backend({4, 7, 2, 1});
    QQmlEngine engine;
    QQmlComponent component(&engine, feature->panel());
    if (component.isError()) qCritical() << component.errors();
    CHECK(component.isReady());
    std::unique_ptr<QObject> panel(component.createWithInitialProperties({
        {"model", QVariant::fromValue(static_cast<QObject*>(&backend))}
    }));
    CHECK(panel);
    auto shown = [&] { return panel->property("shown").toString(); };
    CHECK(shown() == "Unavailable");
    ivx::radio::Snapshot snapshot{};
    CHECK(readRadio(backend.request(), snapshot));
    CHECK(snapshot.reason == system_ivxapi_Reason_Reason_OK);
    CHECK(snapshot.frequency_hz == 100900000);
    // The NativeControls test clock starts at 100 ns.
    CHECK(snapshot.observed_ns == 100 && snapshot.valid_until_ns == 200);
    auto foreign = snapshot;
    foreign.profile_session++;
    CHECK(!backend.accept(foreign, 100));
    CHECK(shown() == "Unavailable");
    CHECK(backend.accept(snapshot, 100));
    CHECK(shown() == "100.9 MHz");
    auto conflict = snapshot;
    conflict.frequency_hz = 99500000;
    CHECK(!backend.accept(conflict, 101));
    auto stale = snapshot;
    stale.state_revision--;
    stale.frequency_hz = 99500000;
    CHECK(!backend.accept(stale, 101));
    CHECK(shown() == "100.9 MHz");
    backend.invalidate(102);
    CHECK(shown() == "Unavailable");
    CHECK(!backend.accept(snapshot, 103));
    snapshot.observed_ns = 104;
    auto expired = snapshot;
    expired.valid_until_ns = 104;
    CHECK(!backend.accept(expired, 104));
    CHECK(backend.accept(snapshot, 104));
    QTimer::singleShot(1000, &app, &QCoreApplication::quit);
    QObject::connect(&backend, &ivx::SnapshotModel::changed, &app, &QCoreApplication::quit);
    app.exec();
    CHECK(shown() == "Unavailable");
    snapshot.observed_ns = 201;
    snapshot.valid_until_ns = 300;
    CHECK(backend.accept(snapshot, 201));
    backend.revoke();
    CHECK(!backend.accept(snapshot, 202));
    CHECK(shown() == "Unavailable");
    std::puts("PASS Theia Radio read, radio plugin, metadata, scoped snapshot, QML, stale, loss, expiry, revocation");
}
