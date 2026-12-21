#pragma once

#include "SnapshotModel.h"
#include <QJsonObject>
#include <QStringList>
#include <map>
#include <memory>

class QQuickItem;

namespace ivx {

// One registry on the host's Qt thread. Activation creates content for
// the shell. The caller owns the presentation decision and surface.
class Registry {
public:
    enum class State { Missing, Registered, Disabled, Ready, Active, Failed };

    Registry();
    ~Registry();

    // Each input is an explicit path and its trusted SITL build manifest.
    // Discovery registers metadata only. Initialization loads native code.
    bool discover(const QString& path, const QJsonObject& expected);
    QStringList ids() const;
    State state(const QString& id) const;
    QString error(const QString& id) const;
    bool available(const QString& id) const;

    bool initialize(const QString& id, std::unique_ptr<SnapshotModel> model);
    QQuickItem* activate(const QString& id);
    bool deactivate(const QString& id);
    bool setEnabled(const QString& id, bool enabled);
    bool remove(const QString& id);

private:
    struct Entry;
    Entry* find(const QString& id) const;
    std::map<QString, std::unique_ptr<Entry>> entries_;
};

}  // namespace ivx
