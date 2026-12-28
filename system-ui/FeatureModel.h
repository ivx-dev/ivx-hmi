#pragma once

#include "Contracts.h"
#include "Registry.h"
#include <QAbstractListModel>

namespace ivx::ui {

// The registry, projected for QML. Rebuilt with a new revision each time Core
// reports a change. Only features with a System UI descriptor ("ui") appear.
class FeatureModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged FINAL)
    Q_PROPERTY(int count READ count NOTIFY revisionChanged FINAL)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY revisionChanged FINAL)

public:
    enum Role { Id = Qt::UserRole + 1, Name, Icon, Launcher, State, Available, Full, Card, Error, Views, DefaultView, ViewOf };

    explicit FeatureModel(Registry& registry);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    const RegistrySnapshot& snapshot() const { return snapshot_; }
    // The menu of the settings (Nina, Plugins, System), of the plugin whose page they are: {feature, views, defaultView}; empty without one.
    QVariantMap settings() const;
    int revision() const { return int(snapshot_.revision); }
    int count() const { return int(snapshot_.applications.size()); }
    void refresh();

signals:
    void revisionChanged();

private:
    Registry& registry_;
    RegistrySnapshot snapshot_;
};

}  // namespace ivx::ui
