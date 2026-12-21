#include "Registry.h"
#include "Feature.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QPluginLoader>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QRegularExpression>
#include <QTimer>

namespace ivx {

struct Registry::Entry : QObject {
    Registry& owner;
    const QString id;
    const QJsonArray required;
    QPluginLoader loader;
    QProcess backend;
    QTimer timeout;
    State state = State::Registered;
    State afterStop = State::Registered;
    QString error;
    std::unique_ptr<SnapshotModel> model;
    std::unique_ptr<QQmlEngine> engine;
    std::unique_ptr<QQmlComponent> component;
    std::unique_ptr<QQuickItem> panel;

    Entry(Registry& owner, const QString& app, const QString& executable, const QJsonObject& meta)
        : owner(owner), id(meta["id"].toString()), required(meta["requires"].toArray()), loader(app) {
        backend.setProgram(executable);
        backend.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        timeout.setSingleShot(true);
        connect(&timeout, &QTimer::timeout, this, [this] {
            if (state == State::Starting) fail("Backend readiness timeout");
            else if (state == State::Stopping) backend.kill();
        });
        connect(&backend, &QProcess::started, this, [this] {
            if (state == State::Starting) send(model->binding());
            else backend.closeWriteChannel();
        });
        connect(&backend, &QProcess::readyReadStandardOutput, this, &Entry::readFrames);
        connect(&backend, &QProcess::errorOccurred, this, [this](QProcess::ProcessError reason) {
            if (reason == QProcess::Crashed) return;  // finished handles unexpected exit.
            if (state == State::Stopping) {
                if (reason == QProcess::FailedToStart) stopped();
            } else {
                fail(backend.errorString());
            }
        });
        connect(&backend, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            if (state == State::Stopping) stopped();
            else fail(status == QProcess::CrashExit ? "Backend crashed"
                                                   : QString("Unexpected backend exit %1").arg(code));
        });
    }

    ~Entry() override {
        backend.disconnect(this);
        timeout.stop();
        release();
        if (backend.state() != QProcess::NotRunning) {
            backend.kill();
            backend.waitForFinished();
        }
    }

    void transition(State next) {
        state = next;
        QTimer::singleShot(0, &owner, &Registry::changed);
    }

    void release() {
        panel.reset();
        component.reset();
        engine.reset();
        if (model) model->revoke();
        model.reset();
        if (loader.isLoaded()) loader.unload();
    }

    void stopped() {
        timeout.stop();
        if (backend.isOpen()) backend.readAllStandardOutput();
        transition(afterStop);
    }

    void stop(State next) {
        afterStop = next;
        transition(State::Stopping);
        release();
        if (backend.state() == QProcess::NotRunning) return stopped();
        // Revoke first. Ignore trailing replies, close stdin, then bound the drain.
        backend.closeWriteChannel();
        timeout.start(500);
    }

    bool fail(QString reason) {
        error = std::move(reason);
        stop(State::Failed);
        return false;
    }

    void send(const QByteArray& frame) {
        if (frame.isEmpty() || frame.size() > 510 || backend.bytesToWrite() > 65536 ||
            backend.write(frame + '\n') != frame.size() + 1)
            fail("Backend pipe write failed");
    }

    void start(std::unique_ptr<SnapshotModel> projection) {
        model = std::move(projection);
        model->fixtureInput_ = [this](const QByteArray& frame) {
            if (state == State::Ready || state == State::Active) send(frame);
        };
        error.clear();
        transition(State::Starting);
        timeout.start(3000);
        backend.start();
    }

    void readFrames() {
        while (backend.canReadLine()) {
            const auto line = backend.readLine(512);
            if (state == State::Stopping) continue;
            if (!line.endsWith('\n')) {
                fail("Oversize backend frame");
                return;
            }
            const auto frame = line.chopped(1);
            if (state == State::Starting) {
                if (frame != id.toUtf8() + "-backend " IVX_CONTRACT_HASH) {
                    fail("Incompatible backend");
                    return;
                }
                load();
            } else if ((state == State::Ready || state == State::Active) && !model->receive(frame)) {
                fail("Invalid backend reply");
                return;
            }
        }
        if (state != State::Stopping && backend.bytesAvailable() > 510) fail("Oversize backend frame");
    }

    bool load() {
        timeout.stop();
        auto* plugin = qobject_cast<Feature*>(loader.instance());
        if (!plugin) return fail(loader.errorString());
        const QUrl url("qrc:/ivx/" + id + "/Panel.qml");
        if (plugin->panel() != url) return fail("Unexpected panel URL");
        engine = std::make_unique<QQmlEngine>();
        component = std::make_unique<QQmlComponent>(engine.get(), url);
        if (!component->isReady()) return fail(component->errorString());
        transition(State::Ready);
        return true;
    }
};

Registry::Registry() = default;
Registry::~Registry() = default;

Registry::Entry* Registry::find(const QString& id) const {
    auto entry = entries_.find(id);
    return entry == entries_.end() ? nullptr : entry->second.get();
}

bool Registry::discover(const QString& app, const QString& backend, const QJsonObject& expected) {
    const QFileInfo file(app), executable(backend);
    const auto id = expected.value("id").toString();
    static const QRegularExpression validId("\\A[a-z][a-z0-9_]*\\z");
    if (!file.isAbsolute() || !file.isFile() || !validId.match(id).hasMatch() || find(id) ||
        !executable.isAbsolute() || !executable.isFile() || !executable.isExecutable() ||
        expected.value("hostApi") != 1 || expected.value("profile") != "sitl" ||
        expected.value("contractSha256") != IVX_CONTRACT_HASH ||
        expected.value("requires").toArray().isEmpty() ||
        expected.value("backend") != id + "-backend" || expected.value("app") != id + "-app")
        return false;

    auto entry = std::make_unique<Entry>(*this, file.canonicalFilePath(),
                                         executable.canonicalFilePath(), expected);
    const auto metadata = entry->loader.metaData();
    if (metadata.value("IID") != IVX_FEATURE_IID ||
        metadata.value("MetaData").toObject() != expected)
        return false;
    entries_.emplace(id, std::move(entry));
    QTimer::singleShot(0, this, &Registry::changed);
    return true;
}

QStringList Registry::ids() const {
    QStringList ids;
    for (const auto& entry : entries_) ids.append(entry.first);
    return ids;
}

Registry::State Registry::state(const QString& id) const {
    auto* entry = find(id);
    return entry ? entry->state : State::Missing;
}

QString Registry::error(const QString& id) const {
    auto* entry = find(id);
    return entry ? entry->error : QString();
}

qint64 Registry::backendPid(const QString& id) const {
    auto* entry = find(id);
    return entry ? entry->backend.processId() : 0;
}

bool Registry::available(const QString& id) const {
    auto* entry = find(id);
    return entry && (entry->state == State::Ready || entry->state == State::Active) &&
           entry->model->available();
}

bool Registry::initialize(const QString& id, const QStringList& dependencies,
                          std::unique_ptr<SnapshotModel> model) {
    auto* entry = find(id);
    if (!entry || (entry->state != State::Registered && entry->state != State::Failed))
        return false;
    for (const auto& dependency : entry->required) {
        if (dependency.toString().isEmpty() || !dependencies.contains(dependency.toString()))
            return entry->fail("Missing dependency " + dependency.toString());
    }
    if (!model) return entry->fail("Missing host model");
    entry->start(std::move(model));
    return true;
}

QQuickItem* Registry::activate(const QString& id) {
    auto* entry = find(id);
    if (!entry || entry->state != State::Ready) return nullptr;
    std::unique_ptr<QObject> object(entry->component->createWithInitialProperties({
        {"model", QVariant::fromValue(static_cast<QObject*>(entry->model.get()))}
    }));
    auto* item = qobject_cast<QQuickItem*>(object.get());
    if (!item) {
        const auto error = object ? QString("Expected a Qt Quick item") : entry->component->errorString();
        object.reset();
        entry->fail(error);
        return nullptr;
    }
    entry->panel.reset(item);
    object.release();
    entry->transition(State::Active);
    return item;
}

bool Registry::deactivate(const QString& id) {
    auto* entry = find(id);
    if (!entry || (entry->state != State::Active && entry->state != State::Ready &&
                   entry->state != State::Starting)) return false;
    entry->stop(State::Registered);
    return true;
}

bool Registry::setEnabled(const QString& id, bool enabled) {
    auto* entry = find(id);
    if (!entry || entry->state == State::Stopping) return false;
    if (enabled == (entry->state != State::Disabled)) return true;
    entry->error.clear();
    if (enabled) entry->transition(State::Registered);
    else entry->stop(State::Disabled);
    return true;
}

bool Registry::remove(const QString& id) {
    const auto current = state(id);
    if (current != State::Registered && current != State::Failed && current != State::Disabled)
        return false;
    entries_.erase(id);
    QTimer::singleShot(0, this, &Registry::changed);
    return true;
}

}  // namespace ivx
