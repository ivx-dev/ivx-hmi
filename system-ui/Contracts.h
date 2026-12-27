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
};

// One of a plugin's views (IVX-HMI-BAR): a button in its launcher's ellipse. It selects `presentation`, a full one, with
// `view` for its page: its own view's id, or empty for another plugin's full page that is a view of this one (view_of).
struct ViewDescriptor {
    QString id, name, icon;
    QString presentation;
    QString view;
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
    QList<ViewDescriptor> views;  // its own, then those of others that are view_of it
    QString defaultView;          // what a press opens: empty, its own page
    QString viewOf;               // whose views its full page is among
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
    bool hasView(const QString& id) const {
        const auto* full = first("full");
        for (const auto& v : views) if (full && v.presentation == full->id && v.view == id) return true;
        return false;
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
