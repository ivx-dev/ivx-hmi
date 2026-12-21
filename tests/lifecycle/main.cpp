#include "Registry.h"
#include "radio-backend/Projection.h"
#include "receiver-backend/Projection.h"
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QPointer>
#include <QtCore/qtestsupport_core.h>
#include <csignal>
#include <cerrno>
#include <QQuickItem>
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

using Radio = ivx::radio::Projection;
using Receiver = ivx::receiver::Projection;

static bool reaped(qint64 pid) {
    return pid > 0 && ::kill(pid, 0) < 0 && errno == ESRCH;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 10);
    ivx::Registry core;
    const auto radio = manifest(argv[2]);
    const auto receiver = manifest(argv[4]);
    const QStringList deps{"Radio.Snapshot"};
    auto wait = [&](QString id, State expected) {
        if (QTest::qWaitFor([&] { return core.state(id) == expected; }, 4000)) return true;
        qCritical() << id << "state" << int(core.state(id)) << core.error(id);
        return false;
    };
    CHECK(radio["service"] == receiver["service"] && radio["service"] == "radio-service");
    CHECK(radio["id"] != receiver["id"]);
    auto wrong = radio;
    wrong["contractSha256"] = "incompatible";
    CHECK(!core.discover(argv[1], argv[7], wrong));
    wrong = radio;
    wrong["profile"] = "production";
    CHECK(!core.discover(argv[1], argv[7], wrong));
    CHECK(!core.discover(argv[1], argv[7], receiver));
    CHECK(core.ids().isEmpty());

    CHECK(core.discover(argv[1], argv[7], radio));
    CHECK(!core.discover(argv[1], argv[7], radio));
    CHECK(core.state("radio") == State::Registered && !core.backendPid("radio"));
    CHECK(!core.initialize("radio", {}, std::make_unique<Radio>(scope)));
    CHECK(core.state("radio") == State::Failed && !core.backendPid("radio"));
    CHECK(core.error("radio").contains("Radio.Snapshot"));

    auto model = std::make_unique<Radio>(scope);
    QPointer<Radio> stub = model.get();
    CHECK(core.initialize("radio", deps, std::move(model)));
    CHECK(core.state("radio") == State::Starting && !core.activate("radio"));
    CHECK(wait("radio", State::Ready) && core.error("radio").isEmpty());
    const auto radioPid = core.backendPid("radio");
    CHECK(radioPid > 0 && radioPid != app.applicationPid() && !core.available("radio"));
    QPointer<QQuickItem> panel = core.activate("radio");
    CHECK(panel && shown(panel) == "Unavailable" && !core.activate("radio"));
    stub->inject(sample(1, 100900000));
    CHECK(QTest::qWaitFor([&] { return panel && shown(panel) == "100.9 MHz"; }, 1000));
    CHECK(core.available("radio"));

    // Real child, wrong identity. Refuse the handshake before loading the app.
    CHECK(core.discover(argv[3], argv[7], receiver));
    CHECK(core.initialize("receiver", deps, std::make_unique<Receiver>(scope)));
    CHECK(wait("receiver", State::Failed));
    CHECK(core.error("receiver").contains("Incompatible backend"));
    CHECK(!core.backendPid("receiver") && core.remove("receiver"));

    // A QML failure after backend readiness must also tear down the child.
    CHECK(core.discover(argv[5], argv[9], manifest(argv[6])));
    CHECK(core.initialize("broken", deps, std::make_unique<Radio>(scope)));
    CHECK(wait("broken", State::Failed) && !core.activate("broken"));
    CHECK(!core.backendPid("broken") && core.error("broken").contains("MissingDependency"));
    stub->inject(sample(2, 102300000));
    CHECK(QTest::qWaitFor([&] { return panel && shown(panel) == "102.3 MHz"; }, 1000));
    CHECK(core.remove("broken"));
    std::puts("PASS dependency checks, wrong backend, QML rollback and live Radio");

    CHECK(core.discover(argv[3], argv[8], receiver));
    auto second = std::make_unique<Receiver>(scope);
    QPointer<Receiver> peer = second.get();
    CHECK(core.initialize("receiver", deps, std::move(second)));
    CHECK(wait("receiver", State::Ready));
    QPointer<QQuickItem> other = core.activate("receiver");
    CHECK(other);
    peer->inject(sample(1, 101500000));
    CHECK(QTest::qWaitFor([&] { return other && shown(other) == "101500000 Hz"; }, 1000));
    const auto peerPid = core.backendPid("receiver");
    CHECK(peerPid > 0 && peerPid != radioPid && peerPid != app.applicationPid());
    CHECK(::kill(peerPid, SIGKILL) == 0);
    CHECK(wait("receiver", State::Failed) && core.error("receiver") == "Backend crashed");
    CHECK(!peer && !other && reaped(peerPid) && !core.available("receiver"));
    CHECK(core.backendPid("radio") == radioPid && core.state("radio") == State::Active);
    stub->inject(sample(3, 98700000));
    CHECK(QTest::qWaitFor([&] { return panel && shown(panel) == "98.7 MHz"; }, 1000));
    std::puts("PASS managed backend crash revokes its binding and preserves the other feature");

    // Explicit recovery. A new binding never inherits the old observation.
    auto retry = std::make_unique<Receiver>(scope);
    peer = retry.get();
    CHECK(core.initialize("receiver", deps, std::move(retry)));
    CHECK(wait("receiver", State::Ready) && core.error("receiver").isEmpty());
    other = core.activate("receiver");
    CHECK(other && shown(other) == "Unavailable");
    const auto newPid = core.backendPid("receiver");
    CHECK(newPid > 0 && newPid != peerPid);
    peer->inject(sample(2, 93200000));  // Close with a reply outstanding.
    CHECK(core.deactivate("receiver") && !peer && !other);
    CHECK(core.state("receiver") == State::Stopping && !core.remove("receiver"));
    CHECK(!core.initialize("receiver", deps, std::make_unique<Receiver>(scope)));
    CHECK(wait("receiver", State::Registered) && reaped(newPid));
    CHECK(core.initialize("receiver", deps, std::make_unique<Receiver>(scope)));
    CHECK(wait("receiver", State::Ready));
    other = core.activate("receiver");
    CHECK(other && shown(other) == "Unavailable");
    const auto disablePid = core.backendPid("receiver");
    // A stopped child cannot drain stdin. Core must still finish teardown.
    CHECK(disablePid > 0 && ::kill(disablePid, SIGSTOP) == 0);
    CHECK(core.setEnabled("receiver", false) && !other);
    CHECK(wait("receiver", State::Disabled) && reaped(disablePid));
    CHECK(!core.initialize("receiver", deps, std::make_unique<Receiver>(scope)));
    CHECK(core.setEnabled("receiver", true));
    CHECK(core.initialize("receiver", deps, std::make_unique<Receiver>(scope)));
    CHECK(core.deactivate("receiver"));  // Cancel while starting.
    CHECK(wait("receiver", State::Registered) && !core.backendPid("receiver"));
    CHECK(core.remove("receiver") && core.state("receiver") == State::Missing);
    std::puts("PASS fresh retry, pending reply teardown, stalled child shutdown and startup cancellation");

    stub->inject(sample(4, 99000000, 300000000));
    CHECK(QTest::qWaitFor([&] { return panel && shown(panel) == "99 MHz"; }, 1000));
    CHECK(QTest::qWaitFor([&] { return panel && shown(panel) == "Unavailable"; }, 2000));
    CHECK(!core.available("radio") && core.state("radio") == State::Active);
    CHECK(core.deactivate("radio") && !panel && !stub);
    CHECK(wait("radio", State::Registered) && reaped(radioPid));
    CHECK(core.remove("radio") && core.ids().isEmpty());
    std::puts("PASS steady-clock expiry and coordinated shutdown");
}
