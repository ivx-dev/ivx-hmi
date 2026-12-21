#include "Registry.h"
#include "radio-backend/Backend.h"
#include "receiver-backend/Backend.h"
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QPointer>
#include <QProcess>
#include <QQuickItem>
#include <QTimer>
#include <cstdio>

#define CHECK(condition) do { if (!(condition)) { \
    qCritical() << "Failed at" << __LINE__ << #condition; return 1; \
} } while (false)

using State = ivx::Registry::State;

static QJsonObject manifest(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

// Test stub shared by both generated readers. No service is started here.
static constexpr ivx::radio::Request scope{4, 7, 2, 1};

static ivx::radio::Snapshot sample(uint64_t sequence, uint32_t hz, uint64_t ttl = 10000000000) {
    const auto now = ivx::SnapshotModel::steadyNow();
    return {system_ivxapi_Reason_Reason_OK, scope.service_epoch, scope.provider_session,
            scope.profile_session, scope.target, sequence, sequence, hz, now, now + ttl};
}

static QString shown(const QQuickItem* panel) {
    return panel->property("shown").toString();
}

// Test-only process boundary. Announce readiness after the second plugin
// displays a value so the parent can terminate a known active peer.
static int child(QGuiApplication& app, const QString& path, const QJsonObject& expected) {
    ivx::Registry core;
    CHECK(core.discover(path, expected));
    auto model = std::make_unique<ivx::receiver::Backend>(scope);
    CHECK(model->accept(sample(1, 101500000)));
    CHECK(core.initialize("receiver", std::move(model)));
    auto* panel = core.activate("receiver");
    CHECK(panel && shown(panel) == "101500000 Hz");
    std::puts("ready");
    std::fflush(stdout);
    return app.exec();
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if (argc == 4 && QString(argv[1]) == "--child")
        return child(app, argv[2], manifest(argv[3]));
    CHECK(argc == 7);
    ivx::Registry core;
    const auto radio = manifest(argv[2]);
    const auto receiver = manifest(argv[4]);
    CHECK(radio["provider"] == receiver["provider"]);
    CHECK(radio["id"] != receiver["id"]);
    auto wrong = radio;
    wrong["contractSha256"] = "incompatible";
    CHECK(!core.discover(argv[1], wrong));
    wrong = radio;
    wrong["profile"] = "production";
    CHECK(!core.discover(argv[1], wrong));
    CHECK(!core.discover(argv[1], receiver));
    CHECK(core.ids().isEmpty());

    CHECK(core.discover(argv[1], radio));
    CHECK(!core.discover(argv[1], radio));
    CHECK(core.discover(argv[3], receiver));
    CHECK(core.discover(argv[5], manifest(argv[6])));
    CHECK(core.ids().size() == 3);
    CHECK(core.state("radio") == State::Registered && !core.available("radio"));
    CHECK(!core.activate("radio"));
    auto model = std::make_unique<ivx::radio::Backend>(scope);
    QPointer<ivx::radio::Backend> stub = model.get();
    CHECK(core.initialize("radio", std::move(model)));
    CHECK(core.state("radio") == State::Ready && !core.available("radio"));
    QPointer<QQuickItem> panel = core.activate("radio");
    CHECK(panel && shown(panel) == "Unavailable");
    CHECK(core.state("radio") == State::Active && !core.activate("radio"));
    CHECK(stub->accept(sample(1, 100900000)));
    CHECK(core.available("radio") && shown(panel) == "100.9 MHz");

    CHECK(!core.initialize("broken", std::make_unique<ivx::SnapshotModel>()));
    CHECK(core.state("broken") == State::Failed && !core.activate("broken"));
    CHECK(core.error("broken").contains("MissingDependency"));
    CHECK(stub->accept(sample(2, 102300000)));
    CHECK(core.state("radio") == State::Active && shown(panel) == "102.3 MHz");
    CHECK(core.remove("broken"));

    CHECK(!core.initialize("receiver", nullptr));
    CHECK(core.state("receiver") == State::Failed && !core.error("receiver").isEmpty());
    auto second = std::make_unique<ivx::receiver::Backend>(scope);
    QPointer<ivx::receiver::Backend> peer = second.get();
    CHECK(core.initialize("receiver", std::move(second)));
    CHECK(core.state("receiver") == State::Ready && core.error("receiver").isEmpty());
    QPointer<QQuickItem> other = core.activate("receiver");
    CHECK(other && peer->accept(sample(1, 101500000)));
    CHECK(shown(other) == "101500000 Hz" && shown(panel) == "102.3 MHz");
    CHECK(core.deactivate("receiver") && !other && peer);
    CHECK(core.available("receiver") && core.state("receiver") == State::Ready);
    other = core.activate("receiver");
    CHECK(other && shown(other) == "101500000 Hz");
    CHECK(core.setEnabled("receiver", false));
    CHECK(!other && !peer && core.state("receiver") == State::Disabled);
    CHECK(!core.available("receiver") && !core.activate("receiver"));
    CHECK(!core.initialize("receiver", std::make_unique<ivx::receiver::Backend>(scope)));
    CHECK(core.setEnabled("receiver", true));
    CHECK(core.initialize("receiver", std::make_unique<ivx::receiver::Backend>(scope)));
    other = core.activate("receiver");
    CHECK(other && shown(other) == "Unavailable");
    CHECK(core.remove("receiver") && !other);
    CHECK(core.state("receiver") == State::Missing);

    QProcess process;
    process.start(app.applicationFilePath(), {"--child", argv[3], argv[4]});
    CHECK(process.waitForReadyRead(5000) && process.readLine() == "ready\n");
    process.kill();
    CHECK(process.waitForFinished(5000) && process.exitStatus() == QProcess::CrashExit);
    CHECK(stub->accept(sample(3, 98700000)));
    CHECK(core.state("radio") == State::Active && shown(panel) == "98.7 MHz");
    std::puts("PASS two generated identities, lifecycle, failed QML initialization, peer process loss");

    // Exercise automatic expiry on the same steady clock as the stub.
    CHECK(stub->accept(sample(4, 99000000, 50000000)));
    QObject::connect(stub, &ivx::SnapshotModel::changed, &app, &QCoreApplication::quit);
    QTimer::singleShot(2000, &app, &QCoreApplication::quit);
    app.exec();
    CHECK(!core.available("radio") && shown(panel) == "Unavailable");
    CHECK(core.state("radio") == State::Active);
    CHECK(core.remove("radio") && !stub && !panel && core.ids().isEmpty());
    std::puts("PASS steady-clock expiry, availability and teardown");
}
