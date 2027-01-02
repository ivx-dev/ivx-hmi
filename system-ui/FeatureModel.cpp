#include "FeatureModel.h"
#include <QJsonArray>
#include <QJsonObject>
#include <algorithm>
#include <functional>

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
        app.viewOf = ui["menu_of"].toObject()["plugin"].toString();
        app.state = stateName(registry_.state(id));
        app.available = registry_.available(id);
        app.error = registry_.error(id);
        app.generation = registry_.generation(id);
        for (const auto& value : ui["presentations"].toArray()) {
            const auto p = value.toObject();
            app.presentations.append({p["id"].toString(), p["kind"].toString(), p["on_full"] == "fold", p["folded"] == "returns", p["parked"].toBool(), p["priority"].toInt(), p["edge"].toBool(), p["reach"] == "full"});
        }
        // Its tree, depth first (IVX-HMI-VIEW §3); without a page of its own, a press opens its first node with one.
        if (const auto* full = app.menuOf(); full && ui.contains("menu")) {
            const auto menu = ui["menu"].toObject();
            const std::function<void(const QJsonArray&, const QString&)> walk = [&](const QJsonArray& items, const QString& parent) {
                for (const auto& value : items) {
                    const auto v = value.toObject();
                    const auto path = parent.isEmpty() ? v["id"].toString() : parent + "/" + v["id"].toString();
                    app.views.append({v["id"].toString(), v["name"].toString(), v["icon"].toString(), full->id, path, parent,
                                      v["card"].toBool(true), v.contains("items")});
                    walk(v["items"].toArray(), path);
                }
            };
            walk(menu["items"].toArray(), {});
            if (!menu["card"].toBool(true)) {
                for (const auto& v : app.views) if (v.card) { app.defaultView = v.view; break; }
            }
        }
        next.applications.append(app);
    }
    std::stable_sort(next.applications.begin(), next.applications.end(),
                     [](const auto& a, const auto& b) { return a.order < b.order; });
    // A plugin's full page that is a node of another's tree goes after the nodes under the node named (Timers in Agenda's).
    for (const auto& app : next.applications) {
        const auto* full = app.first("full");
        if (app.viewOf.isEmpty() || !full) continue;
        const auto of = std::find_if(next.applications.begin(), next.applications.end(), [&](const auto& a) { return a.id == app.viewOf; });
        if (of == next.applications.end() || !of->viewOf.isEmpty()) continue;
        const auto v = registry_.manifest(app.id)["ui"].toObject()["menu_of"].toObject();
        const auto under = v["under"].toString();
        if (!under.isEmpty() && !of->hasView(under)) continue;  // under a node it does not have: not in its tree
        // after the last node that is under it, at any depth
        qsizetype at = of->views.size();
        if (!under.isEmpty()) {
            at = 0;
            for (qsizetype i = 0; i < of->views.size(); ++i)
                if (of->views[i].view == under || of->views[i].view.startsWith(under + "/")) at = i + 1;
        }
        // another plugin's page that is a node here has an empty path too, and is not the root
        if (!under.isEmpty()) for (auto& n : of->views) if (n.view == under) n.items = true;
        of->views.insert(at, {v["id"].toString(), v["name"].toString(), v["icon"].toString(), full->id, {}, under, true, false});
    }
    // A plugin that came or went is a row; the others' delegates stay. Only a new order of those that stay is a reset.
    auto& now = snapshot_.applications;
    const auto& then = next.applications;
    const auto in = [](const auto& all, const QString& id) { return std::any_of(all.begin(), all.end(), [&](const auto& a) { return a.id == id; }); };
    for (qsizetype i = now.size(); i-- > 0;)
        if (!in(then, now[i].id)) {
            beginRemoveRows({}, int(i), int(i));
            now.removeAt(i);
            endRemoveRows();
        }
    bool same = true;
    for (qsizetype i = 0, at = 0; same && i < then.size(); ++i)
        if (in(now, then[i].id)) same = now[at++].id == then[i].id;
    if (!same) {
        beginResetModel();
        snapshot_ = std::move(next);
        endResetModel();
    } else {
        for (qsizetype i = 0; i < then.size(); ++i)
            if (i >= now.size() || now[i].id != then[i].id) {
                beginInsertRows({}, int(i), int(i));
                now.insert(i, then[i]);
                endInsertRows();
            }
        snapshot_ = std::move(next);
        if (count()) emit dataChanged(index(0), index(count() - 1));
    }
    emit revisionChanged();
}

static QVariantList nodes(const ApplicationDescriptor& app) {
    QVariantList out;
    for (const auto& v : app.views)
        out.append(QVariantMap{{"id", v.id}, {"name", v.name}, {"icon", v.icon}, {"presentation", v.presentation}, {"view", v.view},
                               {"parent", v.parent}, {"card", v.card}, {"items", v.items}});
    return out;
}

QVariantMap FeatureModel::settings() const {
    const auto* app = snapshot_.settings();
    return app ? QVariantMap{{"feature", app->id}, {"views", nodes(*app)}, {"defaultView", app->defaultView}} : QVariantMap{};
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
    case Views: return app.first("full") ? nodes(app) : QVariantList();  // the settings' are of the bar's own button: settings()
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
