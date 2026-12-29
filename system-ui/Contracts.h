#pragma once

// L7 System UI descriptors (IVX System UI Engineering Prototype v0.1, §4).
// The experience exchange (intent, decision, feedback, projection) is L8's
// contract, in //experience; these are what L7 itself renders and lays out.

#include <QList>
#include <QQuickItem>
#include <QRect>
#include <QString>

namespace ivx::ui {

// presentation descriptor: one way a feature can be shown.
struct PresentationDescriptor {
    QString id;      // qualified, "<feature>.<name>"
    QString kind;    // card | full | pane | persona | external
    bool givesWay = false;    // of a pane: folded away for a view that the person opens for all that is free (on_full: fold)
    bool returns = false;     // of a pane: folded away by a person it comes back by itself, or stays so
    bool parkedOnly = false;  // of a pane: its picture is shown only while the car is known to be parked
    int priority = 0;         // of a pane: who keeps the left window (ivx-docs HMI 20.11d): 1 the first, 2 the second, 0 none
    bool edge = false;        // drawn from edge to edge
    bool full = false;        // of a pane: it opens in the middle with all that is free, and has the left window by a swipe (reach: full)
};

// A node of a plugin's menu tree (ivx-docs IVX-HMI-VIEW §3), below its root: a button in its launcher's ellipse. It selects
// `presentation`, a full one, with `view` for its page: its own node's path ("calendar/day"), or empty for another plugin's full
// page that is a node of this one (menu_of). `parent` is the path of the node it is under, empty under the root; `card` says it
// has a page of its own, and `items` that nodes are under it.
struct ViewDescriptor {
    QString id, name, icon;
    QString presentation;
    QString view;
    QString parent;
    bool card = true;
    bool items = false;
};

// application descriptor: a registered feature as the System UI sees it.
struct ApplicationDescriptor {
    QString id;
    QString name;
    QString icon;
    QString version;  // a plugin's
    int order = 100;    // of its tab
    int number = 0;     // a plugin's id, by which those that Home does not name follow
    bool launcher = true;
    bool mandatory = false;
    QList<ViewDescriptor> views;  // its tree's nodes, depth first, and under each the nodes of others that are menu_of it after its own
    QString defaultView;          // what a press opens: empty, its own page; else the first node with a page
    QString viewOf;               // in whose tree its full page is
    QString state;  // Core lifecycle state, by name
    QString error;  // Core's reason, when Failed
    quint64 generation = 0;
    bool available = false;
    QList<PresentationDescriptor> presentations;

    const PresentationDescriptor* presentation(const QString& id) const {
        for (const auto& p : presentations) if (p.id == id) return &p;
        return nullptr;
    }
    const PresentationDescriptor* first(const QString& kind) const {
        for (const auto& p : presentations) if (p.kind == kind) return &p;
        return nullptr;
    }
    // What its menu is of: its full page, or the page of the settings.
    const PresentationDescriptor* menuOf() const {
        const auto* full = first("full");
        return full ? full : first("settings");
    }
    bool hasView(const QString& path) const {
        const auto* full = menuOf();
        for (const auto& v : views) if (full && v.presentation == full->id && v.view == path) return true;
        return false;
    }
    // What going to a node of its own shows: the node, if it has a page, else the first node below it with one, depth first; the
    // root ("") is its own page or the default view. Not one of its nodes: what a press on its launcher opens.
    QString opening(const QString& path) const {
        if (path.isEmpty() || !hasView(path)) return defaultView;
        const auto* full = menuOf();
        bool below = false;
        for (const auto& v : views) {
            if (v.presentation != full->id) continue;
            if (v.view == path) { if (v.card) return path; below = true; continue; }
            if (below && v.view.startsWith(path + "/") && v.card) return v.view;
        }
        return defaultView;
    }
};

// registry snapshot with revision: what the System UI showed when a gesture was made.
struct RegistrySnapshot {
    quint64 revision = 0;
    QList<ApplicationDescriptor> applications;

    const ApplicationDescriptor* find(const QString& id) const {
        for (const auto& a : applications) if (a.id == id) return &a;
        return nullptr;
    }
    const ApplicationDescriptor* owner(const QString& presentation) const {
        for (const auto& a : applications) if (a.presentation(presentation)) return &a;
        return nullptr;
    }
    // Whose page the settings are, and in what groups: the plugin with a menu of its settings page. Without one they have no menu.
    const ApplicationDescriptor* settings() const {
        for (const auto& a : applications) if (!a.first("full") && !a.views.isEmpty()) return &a;
        return nullptr;
    }
};

// layout descriptor: the persistent shell's regions (prototype §2, initial geometry fixture).
struct LayoutDescriptor {
    quint64 revision = 0;
    bool personaExpanded = false;
    QRect window;
    QRect topBar;
    QRect application;
    QRect persona;  // empty when minimized
    QRect pane;     // the left pane; empty: none, or folded away
};

// Visual-tree search: QML items are found by their parent items, not QObject parents.
template <typename Visit>
void walk(QQuickItem* item, const Visit& visit) {
    if (!item) return;
    visit(item);
    for (auto* child : item->childItems()) walk(child, visit);
}

inline QQuickItem* find(QQuickItem* root, const QString& objectName) {
    QQuickItem* found = nullptr;
    walk(root, [&](QQuickItem* item) { if (!found && item->objectName() == objectName) found = item; });
    return found;
}

}  // namespace ivx::ui
