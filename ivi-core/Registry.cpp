#include "Registry.h"
#include "Feature.h"
#include <QFileInfo>
#include <QPluginLoader>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QRegularExpression>

namespace ivx {

struct Registry::Entry {
    explicit Entry(const QString& path) : loader(path) {}
    ~Entry() { reset(); }

    QPluginLoader loader;
    State state = State::Registered;
    QString error;
    std::unique_ptr<SnapshotModel> model;
    std::unique_ptr<QQmlEngine> engine;
    std::unique_ptr<QQmlComponent> component;
    std::unique_ptr<QQuickItem> panel;

    void reset() {
        panel.reset();
        component.reset();
        engine.reset();
        if (model) model->revoke();
        model.reset();
        if (loader.isLoaded()) loader.unload();
    }

    bool fail(QString reason) {
        state = State::Failed;
        error = std::move(reason);
        reset();
        return false;
    }
};

Registry::Registry() = default;
Registry::~Registry() = default;

Registry::Entry* Registry::find(const QString& id) const {
    auto entry = entries_.find(id);
    return entry == entries_.end() ? nullptr : entry->second.get();
}

bool Registry::discover(const QString& path, const QJsonObject& expected) {
    const QFileInfo file(path);
    const auto id = expected.value("id").toString();
    static const QRegularExpression validId("\\A[a-z][a-z0-9_]*\\z");
    if (!file.isAbsolute() || !file.isFile() || !validId.match(id).hasMatch() || find(id) ||
        expected.value("hostApi") != 1 || expected.value("profile") != "sitl" ||
        expected.value("contractSha256") != IVX_CONTRACT_HASH ||
        expected.value("app") != id + "-app")
        return false;

    auto entry = std::make_unique<Entry>(file.canonicalFilePath());
    const auto metadata = entry->loader.metaData();
    if (metadata.value("IID") != IVX_FEATURE_IID ||
        metadata.value("MetaData").toObject() != expected)
        return false;
    entries_.emplace(id, std::move(entry));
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

bool Registry::available(const QString& id) const {
    auto* entry = find(id);
    return entry && entry->model && entry->model->available();
}

bool Registry::initialize(const QString& id, std::unique_ptr<SnapshotModel> model) {
    auto* entry = find(id);
    if (!entry || (entry->state != State::Registered && entry->state != State::Failed))
        return false;
    if (!model) return entry->fail("Missing host model");
    entry->error.clear();
    auto* plugin = qobject_cast<Feature*>(entry->loader.instance());
    if (!plugin) return entry->fail(entry->loader.errorString());
    const QUrl url("qrc:/ivx/" + id + "/Panel.qml");
    if (plugin->panel() != url) return entry->fail("Unexpected panel URL");
    entry->model = std::move(model);
    entry->engine = std::make_unique<QQmlEngine>();
    entry->component = std::make_unique<QQmlComponent>(entry->engine.get(), url);
    if (!entry->component->isReady()) return entry->fail(entry->component->errorString());
    entry->state = State::Ready;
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
    entry->state = State::Active;
    return item;
}

bool Registry::deactivate(const QString& id) {
    auto* entry = find(id);
    if (!entry || entry->state != State::Active) return false;
    entry->state = State::Ready;
    entry->panel.reset();
    return true;
}

bool Registry::setEnabled(const QString& id, bool enabled) {
    auto* entry = find(id);
    if (!entry) return false;
    if (enabled == (entry->state != State::Disabled)) return true;
    entry->state = enabled ? State::Registered : State::Disabled;
    if (!enabled) entry->reset();
    entry->error.clear();
    return true;
}

bool Registry::remove(const QString& id) {
    return entries_.erase(id) != 0;
}

}  // namespace ivx
