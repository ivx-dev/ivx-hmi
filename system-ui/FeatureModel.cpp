#include "FeatureModel.h"
#include <QJsonArray>
#include <QJsonObject>
#include <algorithm>

namespace ivx::ui {

static QString stateName(Registry::State state) {
    switch (state) {
    case Registry::State::Missing: return "Missing";
    case Registry::State::Registered: return "Registered";
    case Registry::State::Disabled: return "Disabled";
    case Registry::State::Starting: return "Starting";
    case Registry::State::Ready: return "Ready";
    case Registry::State::Active: return "Active";
    case Registry::State::Stopping: return "Stopping";
    case Registry::State::Failed: return "Failed";
    }
    return {};
}

FeatureModel::FeatureModel(Registry& registry) : registry_(registry) {
    connect(&registry_, &Registry::changed, this, &FeatureModel::refresh);
    refresh();
}

void FeatureModel::refresh() {
    RegistrySnapshot next;
    next.revision = snapshot_.revision + 1;
    for (const auto& id : registry_.ids()) {
        const auto ui = registry_.manifest(id)["ui"].toObject();
        if (ui.isEmpty()) continue;
        ApplicationDescriptor app;
        app.id = id;
        app.name = ui["name"].toString();
        app.icon = ui["icon"].toString();
        app.order = ui["order"].toInt(100);
        app.number = registry_.manifest(id)["number"].toInt();
        app.launcher = ui["launcher"].toBool(true);
        app.mandatory = ui["mandatory"].toBool(false);
        app.defaultView = ui["default_view"].toString();
        app.viewOf = ui["view_of"].toObject()["plugin"].toString();
        app.state = stateName(registry_.state(id));
        app.available = registry_.available(id);
        app.error = registry_.error(id);
        app.generation = registry_.generation(id);
        for (const auto& value : ui["presentations"].toArray()) {
            const auto p = value.toObject();
            app.presentations.append({p["id"].toString(), p["kind"].toString(), p["on_full"] == "fold", p["folded"] == "returns", p["parked"].toBool(), p["priority"].toInt(), p["edge"].toBool()});
        }
        if (const auto* full = app.first("full"))
            for (const auto& value : ui["views"].toArray()) {
                const auto v = value.toObject();
                app.views.append({v["id"].toString(), v["name"].toString(), v["icon"].toString(), full->id, v["id"].toString()});
            }
        next.applications.append(app);
    }
    std::stable_sort(next.applications.begin(), next.applications.end(),
                     [](const auto& a, const auto& b) { return a.order < b.order; });
    // A plugin's full page that is a view of another's goes after that one's own views, by its order (Timers in Agenda's).
    for (const auto& app : next.applications) {
        const auto* full = app.first("full");
        if (app.viewOf.isEmpty() || !full) continue;
        const auto of = std::find_if(next.applications.begin(), next.applications.end(), [&](const auto& a) { return a.id == app.viewOf; });
        if (of == next.applications.end() || !of->viewOf.isEmpty()) continue;
        const auto v = registry_.manifest(app.id)["ui"].toObject()["view_of"].toObject();
        of->views.append({v["id"].toString(), v["name"].toString(), v["icon"].toString(), full->id, {}});
    }
    // Same features in the same order: update in place, so delegates (launcher
    // buttons) persist. Membership or order changed: reset.
    bool same = next.applications.size() == snapshot_.applications.size();
    for (qsizetype i = 0; same && i < next.applications.size(); ++i)
        same = next.applications[i].id == snapshot_.applications[i].id;
    if (same) {
        snapshot_ = std::move(next);
        if (count()) emit dataChanged(index(0), index(count() - 1));
    } else {
        beginResetModel();
        snapshot_ = std::move(next);
        endResetModel();
    }
    emit revisionChanged();
}

int FeatureModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : count();
}

QVariant FeatureModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= count()) return {};
    const auto& app = snapshot_.applications[index.row()];
    switch (role) {
    case Id: return app.id;
    case Name: return app.name;
    case Icon: return app.icon;
    case Launcher: return app.launcher;
    case State: return app.state;
    case Available: return app.available;
    case Error: return app.error;
    case Full: { const auto* p = app.first("full"); return p ? p->id : QString(); }
    case Card: { const auto* p = app.first("card"); return p ? p->id : QString(); }
    case Views: {
        QVariantList out;
        for (const auto& v : app.views)
            out.append(QVariantMap{{"id", v.id}, {"name", v.name}, {"icon", v.icon}, {"presentation", v.presentation}, {"view", v.view}});
        return out;
    }
    case DefaultView: return app.defaultView;
    case ViewOf: return app.viewOf;
    }
    return {};
}

QHash<int, QByteArray> FeatureModel::roleNames() const {
    return {{Id, "featureId"}, {Name, "name"}, {Icon, "icon"}, {Launcher, "launcher"},
            {State, "state"}, {Available, "available"}, {Full, "fullPresentation"},
            {Card, "cardPresentation"}, {Error, "error"}, {Views, "views"}, {DefaultView, "defaultView"}, {ViewOf, "viewOf"}};
}

}  // namespace ivx::ui
