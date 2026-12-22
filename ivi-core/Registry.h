#pragma once

#include "SnapshotModel.h"
#include <QJsonObject>
#include <QStringList>
#include <map>
#include <memory>

class QQuickItem;

namespace ivx {

// One registry on the host's Qt thread. The shell owns presentation policy.
class Registry : public QObject {
    Q_OBJECT
public:
    enum class State { Missing, Registered, Disabled, Starting, Ready, Active, Stopping, Failed };

    Registry();
    ~Registry() override;

    // Explicit paths from the trusted SITL build. Discovery reads metadata only.
    bool discover(const QString& app, const QString& backend, const QJsonObject& expected);
    QStringList ids() const;
    State state(const QString& id) const;
    QString error(const QString& id) const;
    bool available(const QString& id) const;
    qint64 backendPid(const QString& id) const;
    // Environment variables (by prefix) no feature backend may inherit, e.g. a
    // persona component's credentials. Applied at each backend start.
    void withholdEnvironment(const QStringList& prefixes) { withheld_ = prefixes; }

    // Success admits an asynchronous start. Wait for Ready before activation.
    bool initialize(const QString& id, const QStringList& dependencies,
                    std::unique_ptr<SnapshotModel> model);
    QQuickItem* activate(const QString& id);  // Borrowed until Active ends.
    // From Ready or Active: create the feature's "full" (Panel.qml) or "card" (Card.qml)
    // item, replacing the one shown before. Borrowed until the next present or Active ends.
    QQuickItem* present(const QString& id, const QString& kind);
    QJsonObject manifest(const QString& id) const;  // Checked metadata, including optional UI.
    // Feature generation: new at discovery and at each failure. A change
    // invalidates sessions and decisions made against the old generation.
    quint64 generation(const QString& id) const;
    bool deactivate(const QString& id);
    bool setEnabled(const QString& id, bool enabled);
    bool remove(const QString& id);  // Only after teardown completes.

signals:
    // Queued, coalesced invalidation for membership, lifecycle and model
    // changes. Re-read ids(), state() and available() on delivery.
    void changed();

private:
    void notify();
    bool notificationPending_ = false;
    struct Entry;
    Entry* find(const QString& id) const;
    std::map<QString, std::unique_ptr<Entry>> entries_;
    quint64 generations_ = 0;
    QStringList withheld_;
};

}  // namespace ivx
